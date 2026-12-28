#include "protocol.hpp"
#include "player_name.hpp"
#include "picture_socket.hpp"
#include "game_doctrine.hpp"
#include "rate_limiter.hpp"
#include <enet/enet.h>
#include <nlohmann/json.hpp>
#include "platform.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <list>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using json = nlohmann::json;
namespace {
std::atomic<bool> running{true};
std::mutex log_mutex;
using Clock=std::chrono::steady_clock;

// Limits on unauthenticated input. The simulation has 32 slots in total, so
// browsers may use at most half of them and desktop clients keep the rest.
constexpr int MAX_HTTP_CONNECTIONS=64;
constexpr int MAX_WEB_SESSIONS=16;
constexpr size_t MAX_WS_MESSAGE=64*1024;
constexpr auto REQUEST_DEADLINE=std::chrono::seconds(10);
constexpr auto JOIN_DEADLINE=std::chrono::seconds(15);
constexpr double MESSAGES_PER_SECOND=20.0,MESSAGE_BURST=40.0;
std::atomic<int> web_sessions{0};

struct Config {
    std::string sim_host="127.0.0.1";
    uint16_t sim_port=7777;
    std::filesystem::path root;
    std::vector<std::string> allowed_hosts;
};
using platform::Socket;
struct SocketCloser { Socket fd; ~SocketCloser(){platform::close_socket(fd);} };
struct SessionSlot {
    bool held;
    SessionSlot():held(web_sessions.fetch_add(1)<MAX_WEB_SESSIONS){if(!held)web_sessions.fetch_sub(1);}
    ~SessionSlot(){if(held)web_sessions.fetch_sub(1);}
};
struct EnetClient {
    ENetHost* host=nullptr; ENetPeer* peer=nullptr;
    ~EnetClient(){if(peer)enet_peer_disconnect_now(peer,0);if(host)enet_host_destroy(host);}
};

void log(const std::string& s) {
    std::lock_guard<std::mutex> lock(log_mutex);
    std::cout << "[web-gateway] " << s << std::endl;
}
std::string trim(const std::string& s) {
    const auto a=s.find_first_not_of(" \t\r\n");
    if(a==std::string::npos) return {};
    return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
std::string lower(std::string s) {
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    return s;
}
std::string base64(const unsigned char* data, size_t len) {
    static constexpr char t[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for(size_t i=0;i<len;i+=3) {
        const unsigned v=(unsigned(data[i])<<16) | ((i+1<len?unsigned(data[i+1]):0)<<8) | (i+2<len?unsigned(data[i+2]):0);
        out.push_back(t[(v>>18)&63]); out.push_back(t[(v>>12)&63]);
        out.push_back(i+1<len?t[(v>>6)&63]:'='); out.push_back(i+2<len?t[v&63]:'=');
    }
    return out;
}
bool send_all(Socket fd,const void* ptr,size_t n) {
    const char* p=static_cast<const char*>(ptr);
    while(n) { const auto k=platform::send_some(fd,p,n); if(k<=0)return false; p+=k;n-=static_cast<size_t>(k); }
    return true;
}
void http_reply(Socket fd,int code,const std::string& status,const std::string& type,const std::string& body) {
    std::ostringstream h; h<<"HTTP/1.1 "<<code<<" "<<status<<"\r\nContent-Type: "<<type
      <<"\r\nContent-Length: "<<body.size()<<"\r\nConnection: close\r\nCache-Control: no-store"
      <<"\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer"
      <<"\r\nContent-Security-Policy: default-src 'self'; connect-src 'self' ws: wss:; object-src 'none'; base-uri 'none'; frame-ancestors 'none'"
      <<"\r\n\r\n";
    const std::string header=h.str(); send_all(fd,header.data(),header.size()); send_all(fd,body.data(),body.size());
}
std::string read_file(const std::filesystem::path& p) {
    std::ifstream f(p,std::ios::binary); if(!f)return {};
    std::ostringstream s;s<<f.rdbuf();return s.str();
}
std::string header_value(const std::string& request,const std::string& wanted) {
    std::istringstream in(request);std::string line,found;std::getline(in,line); // Skip the request line.
    while(std::getline(in,line)) {
        const auto colon=line.find(':');
        if(colon!=std::string::npos&&lower(trim(line.substr(0,colon)))==wanted)found=trim(line.substr(colon+1));
    }
    return found;
}
// DNS rebinding makes Origin and Host agree on an attacker's own name, so the
// same-origin check alone is not enough. IP literals and localhost cannot be
// rebound; any other name must be configured with --allowed-host.
bool host_allowed(const std::string& header,const std::vector<std::string>& allowed) {
    std::string host=lower(header);
    if(!host.empty()&&host.front()=='['){
        const auto end=host.find(']');if(end==std::string::npos)return false;
        in6_addr v6{};return inet_pton(AF_INET6,host.substr(1,end-1).c_str(),&v6)==1;
    }
    host=host.substr(0,host.find(':'));
    if(host.empty())return false;
    in_addr v4{};
    return host=="localhost"||inet_pton(AF_INET,host.c_str(),&v4)==1||
        std::find(allowed.begin(),allowed.end(),host)!=allowed.end();
}
// Resolve a request target to a regular file inside the web root. Absolute
// paths, parent references and symlinks that lead outside it are refused.
bool resolve_static(const std::filesystem::path& root,const std::string& target,std::filesystem::path& file) {
    if(target.empty()||target.front()!='/'||target.find('\\')!=std::string::npos||target.find('\0')!=std::string::npos)return false;
    const std::filesystem::path relative=target.substr(1);
    if(relative.empty()||relative.is_absolute()||relative.has_root_path())return false;
#ifdef _WIN32
    if(target.find(':')!=std::string::npos)return false; // Drive letters and alternate data streams.
#endif
    std::error_code error;
    const auto base=std::filesystem::canonical(root,error);if(error)return false;
    file=std::filesystem::canonical(base/relative,error);if(error)return false;
    const auto inside=file.lexically_relative(base);
    return !inside.empty()&&*inside.begin()!=".."&&std::filesystem::is_regular_file(file,error)&&!error;
}
bool websocket_upgrade(Socket fd,const std::string& request) {
    std::istringstream in(request); std::string line,key,host_header,origin;
    while(std::getline(in,line)) {
        auto colon=line.find(':');
        if(colon!=std::string::npos) {
            const auto name=lower(trim(line.substr(0,colon)));
            const auto value=trim(line.substr(colon+1));
            if(name=="sec-websocket-key") key=value;
            else if(name=="host") host_header=value;
            else if(name=="origin") origin=value;
        }
    }
    if(key.empty()||host_header.empty()||origin.empty()) return false;
    const auto scheme=origin.find("://");
    if(scheme==std::string::npos) return false;
    const auto authority_end=origin.find('/',scheme+3);
    const auto origin_host=origin.substr(scheme+3,authority_end==std::string::npos?std::string::npos:authority_end-(scheme+3));
    if(lower(origin_host)!=lower(host_header)) return false;
    const std::string input=key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const auto digest=platform::sha1(input);
    const std::string accept=base64(digest.data(),digest.size());
    const std::string response="HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+accept+"\r\n\r\n";
    return send_all(fd,response.data(),response.size());
}
bool ws_send(Socket fd,const json& value) {
    // Names and errors may hold truncated or hostile bytes; never throw on them.
    const std::string payload=value.dump(-1,' ',false,json::error_handler_t::replace);
    std::vector<uint8_t> frame; frame.push_back(0x81);
    if(payload.size()<126) frame.push_back(static_cast<uint8_t>(payload.size()));
    else if(payload.size()<=65535) {frame.push_back(126);frame.push_back((payload.size()>>8)&255);frame.push_back(payload.size()&255);}
    else {frame.push_back(127); for(int i=7;i>=0;--i)frame.push_back((payload.size()>>(i*8))&255);}
    frame.insert(frame.end(),payload.begin(),payload.end());
    return send_all(fd,frame.data(),frame.size());
}
class WsInput {
    std::vector<uint8_t> bytes_;
public:
    bool read_ready(Socket fd) {
        uint8_t b[4096]; const auto n=platform::receive_some(fd,b,sizeof(b));
        if(n<=0)return false; bytes_.insert(bytes_.end(),b,b+n); return true;
    }
    // Returns the next text frame. Control frames are consumed on the way;
    // a ping's payload is handed to on_ping so it can be answered.
    template<class OnPing> bool next(std::string& text,bool& closed,OnPing on_ping) {
        while(!closed){
            uint8_t opcode=0;
            if(!frame(opcode,text,closed))return false;
            if(opcode==1)return true;
            if(opcode==9)on_ping(text);
            else if(opcode!=10){closed=true;return false;}
        }
        return false;
    }
private:
    bool frame(uint8_t& opcode,std::string& text,bool& closed) {
        closed=false;
        if(bytes_.size()<2)return false;
        const uint8_t a=bytes_[0],b=bytes_[1]; opcode=a&15;
        // Clients must send complete, masked frames without extensions (RFC 6455).
        if((a&0xF0)!=0x80||(b&0x80)==0) {closed=true;return false;}
        uint64_t len=b&127; size_t pos=2;
        if(len==126){if(bytes_.size()<4)return false;len=(uint64_t(bytes_[2])<<8)|bytes_[3];pos=4;}
        else if(len==127){if(bytes_.size()<10)return false;len=0;for(int i=0;i<8;++i)len=(len<<8)|bytes_[2+i];pos=10;}
        pos+=4;
        if(len>MAX_WS_MESSAGE||(opcode>=8&&len>125)){closed=true;return false;}
        if(bytes_.size()<pos+len)return false;
        if(opcode==8){closed=true;bytes_.erase(bytes_.begin(),bytes_.begin()+static_cast<long>(pos+len));return false;}
        uint8_t mask[4]{}; std::copy_n(bytes_.begin()+static_cast<long>(pos-4),4,mask);
        text.resize(static_cast<size_t>(len));
        for(size_t i=0;i<len;++i)text[i]=static_cast<char>(bytes_[pos+i]^mask[i%4]);
        bytes_.erase(bytes_.begin(),bytes_.begin()+static_cast<long>(pos+len));
        return true;
    }
};
const char* side_text(Side s){return s==Side::Blue?"BLUE":s==Side::Red?"RED":"NEUTRAL";}
template<class T> json arr(const T* p,size_t n){json a=json::array();for(size_t i=0;i<n;++i)a.push_back(p[i]);return a;}
json track_json(const TrackState& t) {
    auto safe=[](const char* p,size_t n){return std::string(p,std::find(p,p+n,'\0'));};
    json j={
      {"id",std::to_string(t.id)},{"side",side_text(t.side)},{"affiliation",static_cast<int>(t.affiliation)},
      {"missile",bool(t.is_missile)},{"submarine",bool(t.is_submarine)},{"aircraft",bool(t.is_aircraft)},
      {"domain",static_cast<int>(t.platform_domain)},{"radar_active",bool(t.radar_active)},
      {"classified",bool(t.classified)},{"identified",bool(t.platform_identified)},{"class_name",safe(t.class_name,sizeof(t.class_name))},{"nationality",safe(t.nationality,sizeof(t.nationality))},{"motion_known",bool(t.motion_known)},
      {"solution",static_cast<int>(t.solution)},{"fcs",static_cast<int>(t.fcs_quality)},
      {"solution_age_sec",t.solution_age_sec},{"bearing_deg",t.bearing_deg},
      {"uncertainty_major_nm",t.uncertainty_major_nm},{"uncertainty_minor_nm",t.uncertainty_minor_nm},
      {"bearing_origin_x_nm",t.bearing_origin_x_nm},{"bearing_origin_y_nm",t.bearing_origin_y_nm},
      {"esm_bearing_count",t.esm_bearing_count},{"esm_live_bearing_count",t.esm_live_bearing_count},
      {"esm_bearing_error_deg",t.esm_bearing_error_deg},{"esm_bearing2_error_deg",t.esm_bearing2_error_deg},{"emitter",safe(t.emitter,sizeof(t.emitter))},{"esm_lob_max_range_nm",t.esm_lob_max_range_nm},{"esm_bearing2_deg",t.esm_bearing2_deg},
      {"esm_bearing2_origin_x_nm",t.esm_bearing2_origin_x_nm},{"esm_bearing2_origin_y_nm",t.esm_bearing2_origin_y_nm},
      {"x_nm",t.x_nm},{"y_nm",t.y_nm},{"heading_deg",t.heading_deg},{"speed_kts",t.speed_kts},
      {"follow",json::array()},{"follow_nm",t.follow_nm},{"computer_commanded",bool(t.computer_commanded)},{"ordered_heading_deg",t.ordered_heading_deg},{"ordered_speed_kts",t.ordered_speed_kts},{"speed_limit_kts",t.speed_limit_kts},{"max_speed_kts",t.max_speed_kts},{"aground_min",t.aground_min},{"unmanned_control",t.unmanned_control},{"take_over_min",t.take_over_min},{"control_link",t.control_link},{"can_call_up",t.can_call_up},{"link_jammed",bool(t.link_jammed)},{"navigation_lost",bool(t.navigation_lost)},{"link_jammer",t.link_jammer},{"engine_readiness",t.engine_readiness},{"underway_min",t.underway_min},{"astern",bool(t.astern)},{"sea_limited",bool(t.sea_limited)},{"sea_limit_kts",t.sea_limit_kts},{"press_on",bool(t.press_on)},{"water_from_m",t.water_from_m},{"water_to_m",t.water_to_m},{"helm",static_cast<int>(t.helm)},{"route_points",t.route_count},{"ram_target",std::to_string(t.ram_target)},{"joined",static_cast<int>(t.joined)},
      {"missile_impact_sec",t.missile_estimated_impact_sec},{"torpedo_speed",static_cast<int>(t.torpedo_speed)},{"on_wire",bool(t.on_wire)},{"weapon_target_id",std::to_string(t.weapon_target_id)},{"inbound",static_cast<int>(t.inbound)},
      {"elevation_known",bool(t.elevation_known)},{"elevation_controllable",bool(t.elevation_controllable)},{"elevation_m",t.elevation_m},
      {"ordered_elevation_m",t.ordered_elevation_m},{"vertical_rate_mps",t.vertical_rate_mps},
      {"min_elevation_m",t.min_elevation_m},{"max_elevation_m",t.max_elevation_m},{"em_mast",bool(t.em_mast_deployed)},{"cavitating",bool(t.cavitating)},{"battery_pct",t.battery_pct},{"battery_rate_pct_per_hour",t.battery_rate_pct_per_hour},{"battery_hours",t.battery_hours},{"aip_pct",t.aip_pct},{"snorkel",bool(t.snorkel_deployed)},{"diesels_running",bool(t.diesels_running)},{"can_crash_dive",bool(t.can_crash_dive)},{"thermal_layer_m",t.thermal_layer_m},
     {"dp",t.dp},{"max_dp",t.max_dp},
      {"chaff_count",t.chaff_count},{"chaff_active",bool(t.chaff_active)},{"gun_cooldown_sec",t.gun_cooldown_sec},
      {"gun_range_nm",t.gun_range_nm},{"missile_ammo",t.missile_ammo},{"alt_missile_ammo",t.alt_missile_ammo},
      {"gun_ammo",t.gun_ammo},{"salvo_cooldown_sec",t.salvo_cooldown_sec},{"weapon_range_nm",t.weapon_range_nm},
      {"radar_emcon",static_cast<int>(t.radar_emcon)},{"radar_damaged",bool(t.radar_damaged)},
      {"fire_pct",t.fire_pct},{"flood_pct",t.flood_pct},{"steering",t.steering},{"power_out",bool(t.power_out)},
      {"bridge_out",bool(t.bridge_out)},{"abandoned",bool(t.abandoned)},{"sensors_lost",t.sensors_lost},
      {"label",safe(t.label,sizeof(t.label))},{"weapon_name",safe(t.weapon_name,sizeof(t.weapon_name))},
      {"alt_weapon_name",safe(t.alt_weapon_name,sizeof(t.alt_weapon_name))},
      {"surface_radar_range_nm",arr(t.surface_radar_range_nm,5)},
      {"active_sonar_range_nm",t.active_sonar_range_nm},{"esm_range_nm",t.esm_range_nm}
    };
    if(t.has_flight) j["flight"]={{"throttle",t.throttle},{"fuel_state",t.fuel_state},{"fuel_pct",t.fuel_pct},{"fuel_nm",t.fuel_nm},{"endurance_min",t.endurance_min},{"drop_tanks",t.drop_tanks},
        {"home_id",t.home_id},{"home_nm",t.home_nm},{"returning_to",t.returning_to},{"can_refuel",t.can_refuel},{"gives_fuel",t.gives_fuel},{"fuel_to_give_kg",t.fuel_to_give_kg},{"refuel_from",t.refuel_from},{"refuel_min",t.refuel_min},{"minimum_kts",t.minimum_kts},{"cruise_kts",t.cruise_kts},{"military_kts",t.military_kts},{"afterburner_kts",t.afterburner_kts},
        {"ground_m",t.ground_m},{"low_flight",t.low_flight},{"crash_risk_pct",t.crash_risk_pct},{"climbs_over_ground",bool(t.climbs_over_ground)}};
    if(t.air_capacity) j["air_operations"]={{"capacity",t.air_capacity},{"aboard",t.air_aboard},{"helicopter_spots",t.helicopter_spots},{"runway_m",t.runway_m},{"catapults",t.catapults},{"arresting_gear",bool(t.arresting_gear)},{"steers_for_flying",bool(t.steers_for_flying)},{"deck_wind_kts",t.deck_wind_kts},{"base",bool(t.is_base)}};
    j["sensors"]=json::array();
    for(size_t i=0;i<std::min<size_t>(t.sensor_count,MAX_TRACK_SENSORS);++i){
        const auto&s=t.sensors[i];j["sensors"].push_back({{"id",s.sensor_id},{"family",int(s.family)},
        {"mode",int(s.mode)},{"emitting",bool(s.emitting)},{"controllable",bool(s.controllable)},
        {"name",safe(s.name,sizeof(s.name))},{"range_nm",s.range_nm},{"range_basis",int(s.range_basis)},{"range_requires_emission",bool(s.range_requires_emission)}});
    }
    j["weapons"]=json::array();
    for(size_t i=0;i<std::min<size_t>(t.weapon_count,MAX_TRACK_WEAPONS);++i){
        const auto&w=t.weapons[i];j["weapons"].push_back({{"id",w.weapon_id},{"type",w.weapon_type},
        {"ammo",w.ammo},{"ready",bool(w.ready)},{"max_ammo",w.max_ammo},{"cooldown_sec",w.cooldown_sec},
        {"range_nm",w.range_nm},{"surface_range_nm",w.surface_range_nm},{"reach_nm",w.reach_nm},{"air_run_nm",w.air_run_nm},{"limit",int(w.limit)},{"speed_kts",w.speed_kts},{"damage_dp",w.damage_dp},
        {"bearing_only_launch",bool(w.bearing_only_launch)},{"arc",w.arc},{"waypoints",w.path_points},{"popup",w.popup},
        {"name",safe(w.name,sizeof(w.name))}});
    }
    for(size_t i=0;i<DOCTRINE_FIELDS;++i)j["doctrine"][game_doctrine::fields()[i].key]=t.doctrine.value[i];
    j["mission"]=t.mission;
    for(size_t i=0;i<std::min<size_t>(t.follow_count,MAX_FOLLOWED);++i)j["follow"].push_back(std::to_string(t.follow[i]));
    return j;
}
bool send_command(ENetHost* host,ENetPeer* peer,const json& j,const std::vector<uint32_t>& own_ids) {
    if(!j.is_object() || !j.contains("controlled_id"))return false;
    uint64_t parsed_id=0; try { parsed_id=j["controlled_id"].is_string()?std::stoull(j["controlled_id"].get<std::string>()):j["controlled_id"].get<uint64_t>(); } catch(...) { return false; }
    if(parsed_id>UINT32_MAX)return false; const auto id=static_cast<uint32_t>(parsed_id);
    if(std::find(own_ids.begin(),own_ids.end(),id)==own_ids.end())return false;
    CommandPacket c{};c.controlled_id=id;
    auto number=[&](const char*k,float fallback){return j.contains(k)&&j[k].is_number()?j[k].get<float>():fallback;};
    c.target_heading_deg=number("heading_deg",0.0f);
    c.target_speed_kts=number("speed_kts",0.0f);
    if(j.contains("new_course")&&j["new_course"].is_boolean())c.new_course=j["new_course"].get<bool>()?1:0;
    if(!std::isfinite(c.target_heading_deg)||!std::isfinite(c.target_speed_kts)||
       c.target_heading_deg<0||c.target_heading_deg>=360||c.target_speed_kts<-1000||c.target_speed_kts>1000)return false;
    if(j.contains("helm")&&j["helm"].is_number_integer())c.helm=static_cast<HelmMode>(std::clamp(j["helm"].get<int>(),0,4));
    if(j.contains("target_handle")){try{c.target_contact_handle=j["target_handle"].is_string()?std::stoull(j["target_handle"].get<std::string>()):j["target_handle"].get<uint64_t>();}catch(...){return false;}}
    if(j.contains("elevation_m")&&j["elevation_m"].is_number()){
      c.target_elevation_m=j["elevation_m"].get<float>();
      if(!std::isfinite(c.target_elevation_m))return false;
      c.set_elevation=1;
    }
    if(j.contains("emergency_blow")&&j["emergency_blow"].is_boolean())c.emergency_blow=j["emergency_blow"].get<bool>()?1:0;
    if(j.contains("torpedo_speed")&&j["torpedo_speed"].is_number_integer())c.torpedo_speed=static_cast<TorpedoSpeed>(std::clamp(j["torpedo_speed"].get<int>(),0,3));
    if(j.contains("torpedo_id")&&j["torpedo_id"].is_number_unsigned())c.torpedo_id=j["torpedo_id"].get<uint32_t>();
    if(j.contains("ram")&&j["ram"].is_boolean())c.ram=j["ram"].get<bool>()?1:0;
    if(j.contains("crash_dive")&&j["crash_dive"].is_boolean())c.crash_dive=j["crash_dive"].get<bool>()?1:0;
    if(j.contains("call_up")&&j["call_up"].is_boolean())c.call_up=j["call_up"].get<bool>()?1:0;
    if(j.contains("computer")&&j["computer"].is_boolean())c.computer_order=j["computer"].get<bool>()?SwitchOrder::On:SwitchOrder::Off;
    if(j.contains("follow")&&j["follow"].is_array()){ // Handles as text, like target_handle.
      if(j["follow"].size()>MAX_FOLLOWED)return false;
      c.set_follow=1;c.follow_nm=number("follow_nm",2.0f);
      for(const auto& h:j["follow"]){try{c.follow[c.follow_count++]=h.is_string()?std::stoull(h.get<std::string>()):h.get<uint64_t>();}catch(...){return false;}}
    }
    if(j.contains("press_on")&&j["press_on"].is_boolean())c.press_on_order=j["press_on"].get<bool>()?SwitchOrder::On:SwitchOrder::Off;
    if(j.contains("jam_links")&&j["jam_links"].is_boolean())c.link_jammer_order=j["jam_links"].get<bool>()?SwitchOrder::On:SwitchOrder::Off;
    if(j.contains("snorkel")&&j["snorkel"].is_boolean())c.snorkel_order=j["snorkel"].get<bool>()?MastOrder::Raise:MastOrder::Lower;
    if(j.contains("raise_mast")&&j["raise_mast"].is_boolean())c.mast_order=j["raise_mast"].get<bool>()?MastOrder::Raise:MastOrder::Lower;
    if(j.contains("emcon_order")&&j["emcon_order"].is_number_integer())c.emcon_order=static_cast<EmconModeOrder>(std::clamp(j["emcon_order"].get<int>(),0,3));
    if(j.contains("action")&&j["action"].is_string()){
      const auto a=j["action"].get<std::string>();
      if(a=="fire_missile"){c.fire_missile=1;c.weapon_slot=static_cast<uint8_t>(std::clamp(j.value("weapon_slot",0),0,255));}
      else if(a=="chaff")c.deploy_chaff=1; else if(a=="gun")c.fire_gun=1;
    }
    if(j.contains("sensor")&&j["sensor"].is_object()){
      auto s=j["sensor"];c.set_sensor_emcon=1;c.sensor_id=s.value("id",0u);
      c.sensor_family=static_cast<SensorFamily>(std::clamp(s.value("family",0),0,3));
      c.sensor_emcon=static_cast<EmconMode>(std::clamp(s.value("mode",1),0,2));
    }
    if(j.contains("affiliation")&&j["affiliation"].is_object()){
      auto a=j["affiliation"];if(a.contains("handle")){
        try{c.target_contact_handle=a["handle"].is_string()?std::stoull(a["handle"].get<std::string>()):a["handle"].get<uint64_t>();}catch(...){return false;}
        c.set_contact_affiliation=1;c.contact_affiliation=static_cast<ContactAffiliation>(std::clamp(a.value("value",0),0,3));
      }
    }
    if(j.contains("doctrine")){ // Changes only the settings given, for this unit or its side.
      try{c.doctrine_set=game_doctrine::read(j["doctrine"],c.doctrine);}catch(...){return false;}
      c.doctrine_scope=j.value("doctrine_scope",std::string("unit"))=="side"?DoctrineScope::Side:DoctrineScope::Unit; // Missions are for the desktop client.
    }
    ENetPacket*p=enet_packet_create(&c,sizeof(c),ENET_PACKET_FLAG_RELIABLE);
    if(!p)return false;
    if(enet_peer_send(peer,0,p)!=0){enet_packet_destroy(p);return false;}
    enet_host_flush(host);return true;
}
void web_session(Socket fd,const std::string& request,const Config& config) {
    const SessionSlot slot;
    if(!slot.held){http_reply(fd,503,"Service Unavailable","text/plain","Too many browser sessions");return;}
    if(!websocket_upgrade(fd,request))return;
    WsInput input; bool joined=false; Side side=Side::Neutral; EnetClient enet;
    ENetHost*& host=enet.host; ENetPeer*& peer=enet.peer;
    RateLimiter messages(MESSAGES_PER_SECOND,MESSAGE_BURST);
    const auto join_deadline=Clock::now()+JOIN_DEADLINE;
    bool socket_open=true;
    std::vector<uint32_t> own_ids; uint64_t last_event=0; bool join_requested=false;std::string player; bool transport_connected=false;
    // A failed or timed-out send means the browser is gone or not reading.
    auto emit=[&](json j){j["api_version"]=1;if(!ws_send(fd,j))socket_open=false;return socket_open;};
    auto pong=[&](const std::string& p){std::string f{static_cast<char>(0x8A),static_cast<char>(p.size())};f+=p;if(!send_all(fd,f.data(),f.size()))socket_open=false;};
    emit({{"type","status"},{"state","connecting"},{"message","Connecting to simulation"}});
    host=enet_host_create(nullptr,1,2,0,0);
    if(!host){emit({{"type","error"},{"message","Could not create ENet client"}});return;}
    picture_socket::widen(host);
    ENetAddress address{};address.port=config.sim_port;
    if(enet_address_set_host(&address,config.sim_host.c_str())!=0 || !(peer=enet_host_connect(host,&address,2,0))){
      emit({{"type","error"},{"message","Could not connect to simulation endpoint"}});return;
    }
    while(running&&socket_open) {
      const int ready=platform::wait_readable(fd,10);
      if(!joined&&Clock::now()>join_deadline){emit({{"type","error"},{"message","No side joined in time"}});break;}
      if(ready>0){
        if(!input.read_ready(fd)){socket_open=false;break;}
        std::string msg;bool closed=false;
        while(socket_open&&input.next(msg,closed,pong)){
          if(!messages.allow()){emit({{"type","command_result"},{"accepted",false},{"reason","Too many messages; slow down"}});continue;}
          try{auto j=json::parse(msg);if(j.contains("api_version")&&j["api_version"]!=1){emit({{"type","error"},{"message","Unsupported browser API version"}});continue;}if(j.value("type","")=="join"&&!joined&&j.contains("side")){
            Side requested;if(!parse_player_side(lower(j["side"].get<std::string>()),requested)){
              emit({{"type","join_result"},{"accepted",false},{"reason","Invalid side"}});continue;}
            if(j.contains("name")&&j["name"].is_string())player=player_name::tidy(j["name"].get<std::string>()); // GR-067.
            side=requested;join_requested=true;if(transport_connected){{PlayerNamePacket who;std::memcpy(who.name,player.data(),std::min(player.size(),sizeof(who.name)-1));ENetPacket* np=enet_packet_create(&who,sizeof(who),ENET_PACKET_FLAG_RELIABLE);if(np&&enet_peer_send(peer,0,np)!=0)enet_packet_destroy(np);}JoinPacket p{PacketType::JoinSide,side};ENetPacket* ep=enet_packet_create(&p,sizeof(p),ENET_PACKET_FLAG_RELIABLE);if(ep&&enet_peer_send(peer,0,ep)!=0)enet_packet_destroy(ep);enet_host_flush(host);join_requested=false;}
          } else if(j.value("type","")=="time_rate"&&joined){
            TimeRatePacket p;p.rate=static_cast<uint8_t>(std::clamp(j.value("rate",1),1,255));
            ENetPacket* ep=enet_packet_create(&p,sizeof(p),ENET_PACKET_FLAG_RELIABLE);if(ep&&enet_peer_send(peer,0,ep)!=0)enet_packet_destroy(ep);enet_host_flush(host);
          } else if(j.value("type","")=="name"&&joined&&j.contains("name")&&j["name"].is_string()){
            const auto name=player_name::tidy(j["name"].get<std::string>());PlayerNamePacket who;std::memcpy(who.name,name.data(),std::min(name.size(),sizeof(who.name)-1));
            ENetPacket* np=enet_packet_create(&who,sizeof(who),ENET_PACKET_FLAG_RELIABLE);if(np&&enet_peer_send(peer,0,np)!=0)enet_packet_destroy(np);enet_host_flush(host);
          } else if(j.value("type","")=="turn_ready"&&joined){ // GR-065.
            TurnReadyPacket p;p.ready=j.value("ready",true)?1:0;
            ENetPacket* ep=enet_packet_create(&p,sizeof(p),ENET_PACKET_FLAG_RELIABLE);if(ep&&enet_peer_send(peer,0,ep)!=0)enet_packet_destroy(ep);enet_host_flush(host);
          } else if(j.value("type","")=="command"&&joined){
            if(!send_command(host,peer,j,own_ids))emit({{"type","command_result"},{"accepted",false},{"reason","Invalid order or unit is not owned by this side"}});
            else emit({{"type","command_result"},{"accepted",true}});
          }}catch(const std::exception&e){emit({{"type","error"},{"message",std::string("Invalid message: ")+e.what()}});}
        }
        if(closed){socket_open=false;break;}
      } else if(ready<0&&!platform::interrupted()){socket_open=false;break;}
      ENetEvent ev{};
      while(enet_host_service(host,&ev,0)>0){
        if(ev.type==ENET_EVENT_TYPE_CONNECT){
          transport_connected=true;
          emit({{"type","status"},{"state","transport_connected"},{"message","Waiting for side acceptance"}});
          if(join_requested){{PlayerNamePacket who;std::memcpy(who.name,player.data(),std::min(player.size(),sizeof(who.name)-1));ENetPacket* np=enet_packet_create(&who,sizeof(who),ENET_PACKET_FLAG_RELIABLE);if(np&&enet_peer_send(peer,0,np)!=0)enet_packet_destroy(np);}JoinPacket p{PacketType::JoinSide,side};ENetPacket* ep=enet_packet_create(&p,sizeof(p),ENET_PACKET_FLAG_RELIABLE);if(ep&&enet_peer_send(peer,0,ep)!=0)enet_packet_destroy(ep);enet_host_flush(host);join_requested=false;}
        }else if(ev.type==ENET_EVENT_TYPE_RECEIVE){
          const auto* data=ev.packet->data;const size_t n=ev.packet->dataLength;
          if(n==sizeof(JoinResultPacket)&&data[0]==static_cast<uint8_t>(PacketType::JoinResult)){
            JoinResultPacket r{};std::memcpy(&r,data,sizeof(r));joined=r.result==JoinResultCode::Accepted&&r.protocol_version==NETWORK_PROTOCOL_VERSION&&r.side==side;
            emit({{"type","join_result"},{"accepted",joined},{"side",side_text(r.side)},{"protocol",r.protocol_version},
              {"reason",joined?"Joined":r.result==JoinResultCode::ProtocolMismatch?"Protocol version mismatch":"Server rejected side"}});
          }else if(std::string text;joined&&decode_text(data,n,PacketType::PlayerList,text)){
            auto list=json::parse(text,nullptr,false);if(list.is_object()){list["type"]="players";emit(list);}
          }else if(joined&&n>=sizeof(SnapshotWireHeader)&&data[0]==static_cast<uint8_t>(PacketType::WorldSnapshot)){
            SnapshotPacket snap;
            if(decode_snapshot(data,n,snap)&&snapshot_matches_viewer(snap,side)){
              own_ids.clear();json tracks=json::array();
              for(size_t i=0;i<snap.track_count;++i){const auto&t=snap.tracks[i];if(t.solution==ContactSolution::Exact&&t.side==side&&t.id<=UINT32_MAX)own_ids.push_back(static_cast<uint32_t>(t.id));tracks.push_back(track_json(t));}
              json aircraft=json::array();
              for(const auto& a:snap.aircraft)aircraft.push_back({{"id",std::to_string(a.id)},{"host_id",std::to_string(a.host_id)},{"name",a.name},{"class_name",a.class_name},{"status",a.status},
                {"armed",bool(a.armed)},{"launch_ordered",bool(a.launch_ordered)},{"minutes",a.minutes},{"risk_pct",a.risk_pct},{"waits_for_wind",bool(a.waits_for_wind)},{"host_ready",bool(a.host_ready)}});
              json waiting=json::array();
              for(Side s:{Side::Neutral,Side::Blue,Side::Red})if(snap.turn_waiting_for&(1u<<static_cast<unsigned>(s)))waiting.push_back(player_side_name(s));
              emit({{"type","snapshot"},{"turn",static_cast<int>(snap.turn)},{"turn_ready",bool(snap.turn_ready)},{"turn_waiting_for",std::move(waiting)},{"turn_left_sec",snap.turn_left_sec},{"turn_end_sec",snap.turn_end_sec},{"aircraft",std::move(aircraft)},{"sim_time_sec",snap.sim_time_sec},{"time_rate",snap.time_rate},{"time_rate_wanted",snap.time_rate_wanted},{"map_center_lat",snap.map_center_lat},
                {"map_center_lon",snap.map_center_lon},{"scenario_depth_m",snap.scenario_depth_m},{"wind_from_deg",snap.wind_from_deg},{"wind_kts",snap.wind_kts},{"track_count",snap.track_count},
                {"total_visible_tracks",snap.total_visible_tracks},{"truncated",snap.truncated()},{"tracks",std::move(tracks)}});
            }
          }else if(joined&&n==sizeof(SideEventPacket)&&data[0]==static_cast<uint8_t>(PacketType::SideEvent)){
            SideEventPacket e{};std::memcpy(&e,data,sizeof(e));e.text[sizeof(e.text)-1]='\0';
            if(e.protocol_version==NETWORK_PROTOCOL_VERSION&&e.sequence>last_event){last_event=e.sequence;emit({{"type","event"},{"sequence",e.sequence},{"text",e.text}});}
          }
          enet_packet_destroy(ev.packet);
        }else if(ev.type==ENET_EVENT_TYPE_DISCONNECT){emit({{"type","status"},{"state","disconnected"},{"message","Simulation connection closed"}});socket_open=false;}
      }
      enet_host_flush(host);
    }
}
void handle_http(Socket fd,const Config& config) {
    std::string request;char buf[4096];const auto deadline=Clock::now()+REQUEST_DEADLINE;
    while(request.find("\r\n\r\n")==std::string::npos&&request.size()<16384){
      if(Clock::now()>deadline||!running)return; // Total limit, so a trickle cannot hold a slot.
      if(platform::wait_readable(fd,250)<=0)continue;
      const auto n=platform::receive_some(fd,buf,sizeof(buf));if(n<=0)return;request.append(buf,static_cast<size_t>(n));
    }
    std::istringstream in(request);std::string method,path,version;in>>method>>path>>version;
    if(!host_allowed(header_value(request,"host"),config.allowed_hosts)){
      http_reply(fd,403,"Forbidden","text/plain","Host not allowed. Start the gateway with --allowed-host NAME to use this hostname.");return;}
    if(path=="/health"){http_reply(fd,200,"OK","application/json",R"({"status":"ok","service":"harpoon-web-gateway"})");return;}
    if(path=="/ws"&&lower(request).find("upgrade: websocket")!=std::string::npos){
      web_session(fd,request,config);return;
    }
    if(method!="GET"){http_reply(fd,405,"Method Not Allowed","text/plain","GET only");return;}
    path=path.substr(0,path.find_first_of("?#"));
    if(path=="/")path="/index.html";
    std::filesystem::path file;std::string body;
    if(resolve_static(config.root,path,file))body=read_file(file);
    if(body.empty()){http_reply(fd,404,"Not Found","text/plain","Not found");return;}
    std::string type="text/plain; charset=utf-8";
    if(file.extension()==".html")type="text/html; charset=utf-8";else if(file.extension()==".js")type="text/javascript; charset=utf-8";
    else if(file.extension()==".css")type="text/css; charset=utf-8";else if(file.extension()==".svg")type="image/svg+xml";
    http_reply(fd,200,"OK",type,body);
}
// One connection's failure must never end the process.
void serve(Socket fd,const Config& config) noexcept {
    const SocketCloser closer{fd};
    try{handle_http(fd,config);}
    catch(const std::exception& e){try{log(std::string("Connection closed after error: ")+e.what());}catch(...){}}
    catch(...){}
}
uint16_t parse_port(const std::string& text) {
    size_t used=0;int value=0;try{value=std::stoi(text,&used);}catch(...){used=0;}
    if(used==0||used!=text.size()||value<1||value>65535){std::cerr<<"Invalid port: "<<text<<"\n";std::exit(2);}
    return static_cast<uint16_t>(value);
}
struct Worker { std::thread thread; std::shared_ptr<std::atomic<bool>> done; };
}
int main(int argc,char**argv) {
    Config config;config.root=HARPOON_WEB_ROOT;uint16_t listen_port=8088;std::string bind_host="127.0.0.1";
    for(int i=1;i<argc;++i){std::string a=argv[i];auto value=[&](){if(i+1>=argc){std::cerr<<"Missing value for "<<a<<"\n";std::exit(2);}return std::string(argv[++i]);};
      if(a=="--server")config.sim_host=value();else if(a=="--udp-port")config.sim_port=parse_port(value());
      else if(a=="--http-port")listen_port=parse_port(value());else if(a=="--bind")bind_host=value();
      else if(a=="--web-root")config.root=value();
      else if(a=="--allowed-host"){std::istringstream names(value());std::string name;while(std::getline(names,name,','))if(!trim(name).empty())config.allowed_hosts.push_back(lower(trim(name)));}
      else if(a=="--help"){std::cout<<"harpoon_web_gateway [--server HOST] [--udp-port 7777] [--bind ADDRESS] [--http-port 8088] [--web-root PATH] [--allowed-host NAME[,NAME...]]\n";return 0;}
      else{std::cerr<<"Unknown option: "<<a<<"\n";return 2;}}
    if(enet_initialize()!=0){std::cerr<<"ENet initialization failed\n";return 1;}
    signal(SIGINT,[](int){running=false;});signal(SIGTERM,[](int){running=false;});
#ifdef _WIN32
    signal(SIGBREAK,[](int){running=false;}); // Ctrl-Break, or the console window closing.
#else
    signal(SIGPIPE,SIG_IGN);
#endif
    std::list<Worker> workers;
    const Socket listener=socket(AF_INET,SOCK_STREAM,0);if(!platform::valid(listener)){platform::print_socket_error("socket");enet_deinitialize();return 1;}
    platform::prepare_listener(listener);
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(listen_port);
    if(inet_pton(AF_INET,bind_host.c_str(),&addr.sin_addr)!=1){std::cerr<<"--bind must be an IPv4 address\n";platform::close_socket(listener);enet_deinitialize();return 2;}
    if(bind(listener,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0||listen(listener,32)<0){platform::print_socket_error("bind/listen");platform::close_socket(listener);enet_deinitialize();return 1;}
    log("Listening on "+bind_host+":"+std::to_string(listen_port)+", ENet upstream "+config.sim_host+":"+std::to_string(config.sim_port));
    log("Static UI root: "+config.root.string());
    if(bind_host.rfind("127.",0)!=0)log("WARNING: listening beyond this computer without authentication or TLS; restrict access with a firewall or VPN");
    while(running){
      const int n=platform::wait_readable(listener,250);const bool interrupted=n<0&&platform::interrupted();
      for(auto it=workers.begin();it!=workers.end();)
        if(it->done->load()){it->thread.join();it=workers.erase(it);}else ++it;
      if(n<0&&!interrupted)break;
      if(n<=0)continue;
      const Socket fd=accept(listener,nullptr,nullptr);
      if(!platform::valid(fd)){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;} // e.g. out of descriptors
      platform::set_timeouts(fd,5);
      if(workers.size()>=static_cast<size_t>(MAX_HTTP_CONNECTIONS)){platform::close_socket(fd);continue;}
      try{
        auto done=std::make_shared<std::atomic<bool>>(false);
        workers.push_back({std::thread{},done});
        workers.back().thread=std::thread([fd,&config,done]{serve(fd,config);done->store(true);});
      }catch(const std::exception& e){platform::close_socket(fd);if(!workers.empty()&&!workers.back().thread.joinable())workers.pop_back();log(std::string("Cannot start worker: ")+e.what());}
    }
    platform::close_socket(listener);for(auto& worker:workers)if(worker.thread.joinable())worker.thread.join();enet_deinitialize();return 0;
}
