#include "protocol.hpp"
#include "display_history.hpp"
#include <enet/enet.h>
#include <SDL.h>
#include <SDL_opengl.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string>

static void DrawNTDSSymbol(ImDrawList* dl, ImVec2 pos, const TrackState& t, float px_per_nm, bool show_wra_ring) {
    // Tactical NTDS palette: Blue = friendly, Red = hostile/Red, Amber/Yellow = ESM/unknown
    ImU32 col = IM_COL32(255, 195, 45, 255);
    if (t.side == Side::Blue) col = IM_COL32(70, 185, 255, 255);
    if (t.side == Side::Red)  col = IM_COL32(255, 70, 70, 255);

    const float r = t.is_missile ? 5.0f : 9.0f;
    if (t.is_missile) {
        dl->AddTriangle(ImVec2(pos.x, pos.y - r), ImVec2(pos.x - r, pos.y + r), ImVec2(pos.x + r, pos.y + r), col, 2.0f);
    } else if (t.side == Side::Blue) {
        dl->AddCircle(pos, r, col, 24, 2.0f);
    } else if (t.side == Side::Red) {
        dl->AddQuad(ImVec2(pos.x, pos.y - r), ImVec2(pos.x + r, pos.y),
                    ImVec2(pos.x, pos.y + r), ImVec2(pos.x - r, pos.y), col, 2.0f);
    } else {
        dl->AddRect(ImVec2(pos.x - r, pos.y - r), ImVec2(pos.x + r, pos.y + r), col, 0.0f, 0, 2.0f);
    }

    float rad = t.heading_deg * (3.14159265f / 180.0f);
    float vec_len = 12.0f + (t.speed_kts * 0.4f);
    dl->AddLine(pos, ImVec2(pos.x + std::sin(rad) * vec_len, pos.y - std::cos(rad) * vec_len), col, 1.5f);

    if (t.radar_active && !t.is_missile) {
        dl->AddCircle(pos, 22.0f * px_per_nm, IM_COL32(55, 145, 110, 95), 64, 1.0f);
    }

    if (t.gun_range_nm > 0.0f && !t.is_missile) {
        dl->AddCircle(pos, t.gun_range_nm * px_per_nm, IM_COL32(255, 175, 65, 115), 48, 1.0f);
    }

    if (show_wra_ring && t.weapon_range_nm > 0.0f && !t.is_missile && t.doctrine[DoctrineField::WeaponsSurface] != 0) {
        float wra_range_nm = t.weapon_range_nm * (static_cast<float>(t.doctrine[DoctrineField::RangeSurface]) / 100.0f);
        dl->AddCircle(pos, wra_range_nm * px_per_nm, IM_COL32(255, 95, 95, 95), 64, 1.0f);
    }

    if (t.chaff_active && !t.is_missile) {
        dl->AddCircle(pos, 2.5f * px_per_nm, IM_COL32(230, 235, 255, 175), 32, 1.5f);
    }

    char tag[64];
    std::snprintf(tag, sizeof(tag), "%s%s\n%03.0fT %.0fkts", t.label, (!t.is_missile && t.max_dp>0 && t.dp<t.max_dp) ? " - DAMAGED" : "", t.heading_deg, t.speed_kts);
    dl->AddText(ImVec2(pos.x + 12.0f, pos.y - 8.0f), col, tag);
}

static void ApplyNTDSPalette() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 2.0f;
    style.FrameRounding = 2.0f;
    style.ScrollbarRounding = 2.0f;
    style.FrameBorderSize = 1.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]         = ImVec4(0.04f, 0.07f, 0.10f, 0.98f);
    colors[ImGuiCol_TitleBg]          = ImVec4(0.07f, 0.13f, 0.18f, 1.00f);
    colors[ImGuiCol_TitleBgActive]    = ImVec4(0.10f, 0.20f, 0.27f, 1.00f);
    colors[ImGuiCol_Border]           = ImVec4(0.18f, 0.32f, 0.40f, 0.85f);
    colors[ImGuiCol_FrameBg]          = ImVec4(0.08f, 0.14f, 0.20f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]   = ImVec4(0.13f, 0.24f, 0.33f, 1.00f);
    colors[ImGuiCol_FrameBgActive]    = ImVec4(0.17f, 0.31f, 0.42f, 1.00f);
    colors[ImGuiCol_SliderGrab]       = ImVec4(0.26f, 0.65f, 0.88f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.42f, 0.78f, 0.98f, 1.00f);
    colors[ImGuiCol_CheckMark]        = ImVec4(0.32f, 0.85f, 0.65f, 1.00f);
    colors[ImGuiCol_Button]           = ImVec4(0.11f, 0.21f, 0.29f, 1.00f);
    colors[ImGuiCol_ButtonHovered]    = ImVec4(0.18f, 0.35f, 0.46f, 1.00f);
    colors[ImGuiCol_ButtonActive]     = ImVec4(0.24f, 0.47f, 0.60f, 1.00f);
    colors[ImGuiCol_PlotHistogram]    = ImVec4(0.22f, 0.76f, 0.56f, 1.00f);
    colors[ImGuiCol_Text]             = ImVec4(0.86f, 0.92f, 0.96f, 1.00f);
    colors[ImGuiCol_TextDisabled]     = ImVec4(0.48f, 0.58f, 0.66f, 1.00f);
    colors[ImGuiCol_Separator]        = ImVec4(0.18f, 0.32f, 0.40f, 0.70f);
}

int main(int argc, char** argv) {
    Side my_side = (argc > 1 && std::strcmp(argv[1], "red") == 0) ? Side::Red : Side::Blue;
    const char* host_ip = (argc > 2) ? argv[2] : "127.0.0.1";

    enet_initialize();
    ENetHost* client = enet_host_create(nullptr, 1, 2, 0, 0);
    ENetAddress addr{};
    enet_address_set_host(&addr, host_ip);
    addr.port = 7777;
    ENetPeer* peer = enet_host_connect(client, &addr, 2, 0);

    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window* win = SDL_CreateWindow(my_side == Side::Blue ? "NTDS - BLUE" : "NTDS - RED",
                                        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1180, 780,
                                        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    SDL_GLContext gl_ctx = SDL_GL_CreateContext(win);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ApplyNTDSPalette();
    ImGui_ImplSDL2_InitForOpenGL(win, gl_ctx);
    ImGui_ImplOpenGL3_Init("#version 120");

    SnapshotPacket latest_snap{};
    DisplayHistory history;
    float cmd_heading = (my_side == Side::Blue) ? 90.0f : 270.0f;
    float cmd_speed = 20.0f;
    int cmd_emcon_mode = static_cast<int>(EmconMode::Passive);

    // Defense Doctrine state
    int posture_idx = 1; // 0 = Hold, 1 = Defensive, 2 = Free
    bool auto_chaff = true;
    bool auto_ciws = true;
    int chaff_reserve = 1;

    // Offense WRA Doctrine state
    int wcs_idx = 0; // 0 = Hold, 1 = Tight, 2 = Free
    int salvo_size = 2;
    int max_range_pct = 85;
    int missile_reserve = 0;
    bool auto_guns = true;

    bool synced_initial_orders = false;
    bool received_snapshot = false;
    bool connected = false;
    bool show_wra_ring = true;
    bool show_distance_rings = true;
    uint64_t selected_id = 0;
    bool unit_window = false;
    bool focus_unit_window = false;
    bool enable_inspector = true;
    unsigned visible_tracks = 0;
    TrackState last_selected{};
    float zoom_px_per_nm = 10.0f;
    constexpr ImVec2 default_pan_nm(21.0f, 2.0f);
    ImVec2 pan_nm = default_pan_nm;
    bool dragging_map = false;
    ImVec2 last_mouse_pos(0.0f, 0.0f);

    bool running = true;
    while (running) {
        ENetEvent event;
        while (enet_host_service(client, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) {
                connected = false;
                JoinPacket jp{PacketType::JoinSide, my_side};
                ENetPacket* p = enet_packet_create(&jp, sizeof(jp), ENET_PACKET_FLAG_RELIABLE);
                if (p && enet_peer_send(peer, 0, p) != 0) enet_packet_destroy(p);
            } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                if (event.packet->dataLength == sizeof(JoinResultPacket) &&
                    event.packet->data[0] == static_cast<uint8_t>(PacketType::JoinResult)) {
                    JoinResultPacket reply{};
                    std::memcpy(&reply, event.packet->data, sizeof(reply));
                    connected = reply.result == JoinResultCode::Accepted &&
                        reply.side == my_side && reply.protocol_version == NETWORK_PROTOCOL_VERSION;
                } else if (connected && decode_snapshot(event.packet->data, event.packet->dataLength, latest_snap)) {
                    latest_snap.recent_event[sizeof(latest_snap.recent_event)-1] = 0;
                    for (auto& t : latest_snap.tracks) t.label[sizeof(t.label)-1] = 0;
                    history.update(latest_snap);
                    received_snapshot = true;
                    if (!synced_initial_orders) {
                        for (size_t i = 0; i < latest_snap.track_count; ++i) {
                            const auto& t = latest_snap.tracks[i];
                            if (t.solution == ContactSolution::Exact && !t.is_missile) {
                                cmd_heading = t.heading_deg;
                                cmd_speed = t.speed_kts;
                                cmd_emcon_mode = static_cast<int>(t.radar_emcon);
                                posture_idx = static_cast<int>(t.doctrine.self_defense());
                                auto_chaff = (t.doctrine[DoctrineField::AutoChaff] != 0);
                                auto_ciws = (t.doctrine[DoctrineField::AutoPointDefense] != 0);
                                chaff_reserve = static_cast<int>(t.doctrine[DoctrineField::ChaffReserve]);
                                wcs_idx = static_cast<int>(t.doctrine[DoctrineField::WeaponsSurface]);
                                salvo_size = static_cast<int>(t.doctrine[DoctrineField::RoundsSurface]);
                                max_range_pct = static_cast<int>(t.doctrine[DoctrineField::RangeSurface]);
                                missile_reserve = static_cast<int>(t.doctrine[DoctrineField::MissileReserve]);
                                auto_guns = (t.doctrine[DoctrineField::AutoGuns] != 0);
                                synced_initial_orders = true;
                                break;
                            }
                        }
                    }
                }
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                connected = false;
                received_snapshot = false;
                synced_initial_orders = false;
                latest_snap = SnapshotPacket{};
                history.clear();
            }
        }

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT) running = false;
        }

        int win_w = 1180, win_h = 780;
        SDL_GetWindowSize(win, &win_w, &win_h);
        float map_w = win_w * 0.68f;
        float panel_w = win_w - map_w;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        const TrackState* own_ship = nullptr;
        for (size_t i = 0; i < latest_snap.track_count; ++i) {
            if (latest_snap.tracks[i].solution == ContactSolution::Exact && !latest_snap.tracks[i].is_missile) {
                own_ship = &latest_snap.tracks[i];
                break;
            }
        }

        // Left: NTDS Tactical Plot
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(map_w, (float)win_h));
        ImGui::Begin("NTDS Tactical Plot", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 origin = ImGui::GetCursorScreenPos();
        ImVec2 size = ImGui::GetContentRegionAvail();
        ImVec2 plot_max(origin.x + size.x, origin.y + size.y);
        dl->AddRectFilled(origin, plot_max, IM_COL32(7, 15, 22, 255));

        ImGui::InvisibleButton("tactical_canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        bool hovered = ImGui::IsItemHovered();
        ImVec2 mouse_pos = ImGui::GetMousePos();
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            dragging_map = true;
            last_mouse_pos = mouse_pos;
        } else if (dragging_map && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            float dx_px = mouse_pos.x - last_mouse_pos.x;
            float dy_px = mouse_pos.y - last_mouse_pos.y;
            pan_nm.x -= dx_px / zoom_px_per_nm;
            pan_nm.y += dy_px / zoom_px_per_nm;
            last_mouse_pos = mouse_pos;
        } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            dragging_map = false;
        }

        if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
            zoom_px_per_nm = std::clamp(zoom_px_per_nm + ImGui::GetIO().MouseWheel * 1.5f, 3.0f, 30.0f);
        }

        dl->PushClipRect(origin, plot_max, true);
        ImVec2 center(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
        const TrackState* selected = nullptr;
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            float best = 15.0f * 15.0f;
            uint64_t hit_id = 0;
            for (size_t i = 0; i < latest_snap.track_count; ++i) {
                const auto& t = latest_snap.tracks[i];
                if (t.is_missile) continue;
                float dx = center.x + (t.x_nm-pan_nm.x)*zoom_px_per_nm-mouse_pos.x;
                float dy = center.y - (t.y_nm-pan_nm.y)*zoom_px_per_nm-mouse_pos.y;
                if (dx*dx+dy*dy < best) { best=dx*dx+dy*dy; hit_id=t.id; }
            }
            for (const auto& [id, record] : history.records) {
                if (record.current) continue;
                const auto& t = record.track;
                float dx = center.x + (t.x_nm-pan_nm.x)*zoom_px_per_nm-mouse_pos.x;
                float dy = center.y - (t.y_nm-pan_nm.y)*zoom_px_per_nm-mouse_pos.y;
                if (dx*dx+dy*dy < best) { best=dx*dx+dy*dy; hit_id=id; }
            }
            if (hit_id) {
                selected_id = hit_id;
                unit_window = enable_inspector;
                focus_unit_window = enable_inspector;
            }
        }
        for (size_t i=0; i<latest_snap.track_count; ++i)
            if (selected_id && latest_snap.tracks[i].id==selected_id) selected=&latest_snap.tracks[i];
        if (selected) last_selected=*selected;
        const auto historical = history.records.find(selected_id);
        if (!selected && historical != history.records.end()) last_selected=historical->second.track;
        if (!connected) { selected_id=0; unit_window=false; focus_unit_window=false; last_selected={}; }
        const auto* ring_ship = selected_id ? selected : own_ship;
        if (show_distance_rings && ring_ship) {
            ImVec2 anchor(center.x+(ring_ship->x_nm-pan_nm.x)*zoom_px_per_nm,
                          center.y-(ring_ship->y_nm-pan_nm.y)*zoom_px_per_nm);
            for (int r=10; r<=60; r+=10)
                dl->AddCircle(anchor,r*zoom_px_per_nm,IM_COL32(28,66,82,115),64,1.0f);
        }

        visible_tracks = 0;
        for (size_t i = 0; i < latest_snap.track_count; ++i) {
            const auto& t = latest_snap.tracks[i];
            ImVec2 screen_pos(
                center.x + (t.x_nm - pan_nm.x) * zoom_px_per_nm,
                center.y - (t.y_nm - pan_nm.y) * zoom_px_per_nm
            );
            if (screen_pos.x >= origin.x && screen_pos.x <= plot_max.x &&
                screen_pos.y >= origin.y && screen_pos.y <= plot_max.y) ++visible_tracks;
            DrawNTDSSymbol(dl, screen_pos, t, zoom_px_per_nm, show_wra_ring);
            if (selected_id && t.id == selected_id) dl->AddRect(ImVec2(screen_pos.x-14,screen_pos.y-14), ImVec2(screen_pos.x+14,screen_pos.y+14), IM_COL32(255,220,120,255));
        }
        for (const auto& [id, record] : history.records) {
            if (record.current) continue;
            const auto& t = record.track;
            ImVec2 pos(center.x+(t.x_nm-pan_nm.x)*zoom_px_per_nm,
                       center.y-(t.y_nm-pan_nm.y)*zoom_px_per_nm);
            const ImU32 full = t.side==Side::Blue ? IM_COL32(70,185,255,255) :
                t.side==Side::Red ? IM_COL32(255,70,70,255) : IM_COL32(255,195,45,255);
            const ImU32 ghost = (full & ~IM_COL32_A_MASK) | (89u << IM_COL32_A_SHIFT);
            constexpr float r=9.0f;
            if (t.side==Side::Blue) dl->AddCircle(pos,r,ghost,24,2.0f);
            else if (t.side==Side::Red) dl->AddQuad(ImVec2(pos.x,pos.y-r),ImVec2(pos.x+r,pos.y),ImVec2(pos.x,pos.y+r),ImVec2(pos.x-r,pos.y),ghost,2.0f);
            else dl->AddRect(ImVec2(pos.x-r,pos.y-r),ImVec2(pos.x+r,pos.y+r),ghost,0,0,2.0f);
            char tag[96];
            std::snprintf(tag,sizeof(tag),"%s - %s",t.label,DisplayHistory::status(record));
            dl->AddText(ImVec2(pos.x+12,pos.y-8),full,tag);
            if (selected_id==id) dl->AddRect(ImVec2(pos.x-14,pos.y-14),ImVec2(pos.x+14,pos.y+14),IM_COL32(255,220,120,255));
        }
        dl->PopClipRect();

        if (latest_snap.recent_event[0] != '\0') {
            ImVec2 log_pos(origin.x + 10.0f, plot_max.y - 26.0f);
            dl->AddRectFilled(ImVec2(log_pos.x - 4.0f, log_pos.y - 2.0f),
                              ImVec2(plot_max.x - 10.0f, log_pos.y + 18.0f),
                              IM_COL32(10, 22, 32, 220), 2.0f);
            dl->AddText(log_pos, IM_COL32(165, 220, 240, 255), latest_snap.recent_event);
        }
        ImGui::End();

        // Right: Combat Systems Console
        ImGui::SetNextWindowPos(ImVec2(map_w, 0));
        ImGui::SetNextWindowSize(ImVec2(panel_w, (float)win_h));
        ImGui::Begin("Combat Systems", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);
        ImGui::Text("Sim Time: %.0f s", latest_snap.sim_time_sec);
        if (own_ship) {
            ImGui::Text("Hull Integrity: %d / %d DP", own_ship->dp, own_ship->max_dp);
            float dp_frac = own_ship->max_dp > 0 ? (float)own_ship->dp / own_ship->max_dp : 0.0f;
            ImGui::ProgressBar(std::clamp(dp_frac,0.0f,1.0f), ImVec2(-1, 16));
            ImGui::Text("Damage: %d DP | Actual speed: %.1f kt", own_ship->max_dp-own_ship->dp, own_ship->speed_kts);
            ImGui::Text("Inventory: %u / %u / %u / %u", (unsigned)own_ship->missile_ammo,(unsigned)own_ship->alt_missile_ammo,(unsigned)own_ship->gun_ammo,(unsigned)own_ship->chaff_count);
            ImGui::TextUnformatted("Primary / Secondary / Gun / Chaff");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.30f, 0.30f, 1.0f), "%s", !received_snapshot ? "STATUS: WAITING FOR DATA / DISCONNECTED" : "STATUS: SHIP UNAVAILABLE");
        }

        ImGui::SliderFloat("Zoom (px/nm)", &zoom_px_per_nm, 3.0f, 30.0f);
        ImGui::Checkbox("Distance Rings", &show_distance_rings);
        ImGui::Checkbox("WRA Release Ring", &show_wra_ring);
        ImGui::SameLine();
        if (ImGui::Button("Reset View")) {
            zoom_px_per_nm = 10.0f;
            pan_nm = default_pan_nm;
        }
        ImGui::Separator();

        ImGui::BeginDisabled(!connected || !own_ship);
        bool order_changed = false;
        order_changed |= ImGui::SliderFloat("Heading", &cmd_heading, 0.0f, 359.0f);
        order_changed |= ImGui::SliderFloat("Speed (kts)", &cmd_speed, 0.0f, 32.0f);
        const char* emcon_modes[] = { "Active", "Passive", "Intermittent" };
        const bool emcon_changed = ImGui::Combo("Ship EMCON", &cmd_emcon_mode, emcon_modes, IM_ARRAYSIZE(emcon_modes));
        order_changed |= emcon_changed;

        ImGui::Separator();
        bool doctrine_changed = false;
        ImGui::Text("Defense Doctrine");
        const char* postures[] = { "Hold", "Defensive", "Free" };
        doctrine_changed |= ImGui::Combo("Posture", &posture_idx, postures, IM_ARRAYSIZE(postures));
        doctrine_changed |= ImGui::Checkbox("Auto-Chaff", &auto_chaff);
        ImGui::SameLine();
        doctrine_changed |= ImGui::Checkbox("Auto-CIWS", &auto_ciws);
        doctrine_changed |= ImGui::SliderInt("Chaff Reserve", &chaff_reserve, 0, 5);

        char chaff_btn_label[64];
        if (own_ship && own_ship->chaff_active) {
            std::snprintf(chaff_btn_label, sizeof(chaff_btn_label), "CHAFF BLOOM ACTIVE (%u left)", own_ship->chaff_count);
        } else {
            std::snprintf(chaff_btn_label, sizeof(chaff_btn_label), "MANUAL CHAFF SALVO (%u left)", own_ship ? own_ship->chaff_count : 0);
        }
        bool deploy_chaff = ImGui::Button((std::string(chaff_btn_label) + "###chaff_btn_label").c_str(), ImVec2(-1, 28));

        ImGui::Separator();
        ImGui::Text("Offense WRA Doctrine");
        const char* wcs_modes[] = { "Hold", "Tight", "Free" };
        doctrine_changed |= ImGui::Combo("Weapons Control", &wcs_idx, wcs_modes, IM_ARRAYSIZE(wcs_modes));
        doctrine_changed |= ImGui::SliderInt("Salvo Size", &salvo_size, 1, 4);
        doctrine_changed |= ImGui::SliderInt("Release Range %", &max_range_pct, 25, 100);
        doctrine_changed |= ImGui::SliderInt("Missile Reserve", &missile_reserve, 0, 3);
        doctrine_changed |= ImGui::Checkbox("Auto-Guns", &auto_guns);
        if (own_ship && own_ship->salvo_cooldown_sec > 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "WRA Salvo Cooldown: %us", (unsigned)own_ship->salvo_cooldown_sec);
        }

        ImGui::Separator();
        char gun_btn_label[72];
        if (own_ship && own_ship->gun_cooldown_sec > 0) {
            std::snprintf(gun_btn_label, sizeof(gun_btn_label), "GUN RELOADING (%us) [%u shl]",
                          (unsigned)own_ship->gun_cooldown_sec, (unsigned)own_ship->gun_ammo);
        } else {
            std::snprintf(gun_btn_label, sizeof(gun_btn_label), "FIRE NAVAL GUN (%.1f nm) [%u shl]",
                          own_ship ? own_ship->gun_range_nm : 8.5f, own_ship ? (unsigned)own_ship->gun_ammo : 0u);
        }
        bool fire_gun = ImGui::Button((std::string(gun_btn_label) + "###gun_btn_label").c_str(), ImVec2(-1, 30));

        bool fire_primary = false;
        bool fire_alt = false;
        if (my_side == Side::Red) {
            char p_label[72];
            char a_label[72];
            std::snprintf(p_label, sizeof(p_label), "FIRE SS-N-14 SILEX (30 nm) [%u]",
                          own_ship ? (unsigned)own_ship->missile_ammo : 0u);
            std::snprintf(a_label, sizeof(a_label), "FIRE P-500 BAZALT (75 nm) [%u]",
                          own_ship ? (unsigned)own_ship->alt_missile_ammo : 0u);
            fire_primary = ImGui::Button((std::string(p_label) + "###p_label").c_str(), ImVec2(-1, 30));
            fire_alt     = ImGui::Button((std::string(a_label) + "###a_label").c_str(), ImVec2(-1, 30));
        } else {
            char p_label[72];
            std::snprintf(p_label, sizeof(p_label), "FIRE RGM-84 HARPOON (60 nm) [%u]",
                          own_ship ? (unsigned)own_ship->missile_ammo : 0u);
            fire_primary = ImGui::Button((std::string(p_label) + "###p_label").c_str(), ImVec2(-1, 32));
        }

        ImGui::EndDisabled();
        if (connected && own_ship && doctrine_changed) {
            CommandPacket rules{};
            rules.controlled_id = own_ship->id;
            rules.doctrine_scope = DoctrineScope::Unit;
            const auto set = [&](DoctrineField field, int value) {
                if (rules.doctrine[field] = static_cast<uint8_t>(value); own_ship->doctrine[field] != rules.doctrine[field])
                    rules.doctrine_set |= doctrine_bit(field);
            };
            set(DoctrineField::SelfDefense, posture_idx);
            set(DoctrineField::AutoChaff, auto_chaff);
            set(DoctrineField::AutoPointDefense, auto_ciws);
            set(DoctrineField::ChaffReserve, chaff_reserve);
            // One control for all three kinds of target; it shows the setting for ships.
            const auto set_all = [&](DoctrineField air, DoctrineField surface, DoctrineField subsurface, int value) {
                if (own_ship->doctrine[surface] == value) return;
                for (const auto field : {air, surface, subsurface}) set(field, value);
            };
            set_all(DoctrineField::WeaponsAir, DoctrineField::WeaponsSurface, DoctrineField::WeaponsSubsurface, wcs_idx);
            set_all(DoctrineField::RoundsAir, DoctrineField::RoundsSurface, DoctrineField::RoundsSubsurface, salvo_size);
            set_all(DoctrineField::RangeAir, DoctrineField::RangeSurface, DoctrineField::RangeSubsurface, max_range_pct / 5 * 5);
            set(DoctrineField::MissileReserve, missile_reserve);
            set(DoctrineField::AutoGuns, auto_guns);
            ENetPacket* pkt = enet_packet_create(&rules, sizeof(rules), ENET_PACKET_FLAG_RELIABLE);
            if (pkt && enet_peer_send(peer, 0, pkt) != 0) enet_packet_destroy(pkt);
        }
        if (connected && own_ship && (order_changed || fire_primary || fire_alt || deploy_chaff || fire_gun)) {
            uint8_t fire_flag = (fire_primary || fire_alt) ? 1 : 0;
            uint8_t weapon_slot = fire_alt ? 1 : 0;
            CommandPacket cp{};
            cp.controlled_id = own_ship->id;
            cp.target_heading_deg = cmd_heading;
            cp.target_speed_kts = cmd_speed;
            cp.target_contact_handle = selected_id;
            cp.emcon_order = emcon_changed ? emcon_order_for_mode(static_cast<EmconMode>(cmd_emcon_mode)) : EmconModeOrder::Preserve;
            cp.fire_missile = fire_flag;
            cp.weapon_slot = weapon_slot;
            cp.deploy_chaff = deploy_chaff ? 1 : 0;
            cp.fire_gun = fire_gun ? 1 : 0;
            ENetPacket* pkt = enet_packet_create(&cp, sizeof(cp), ENET_PACKET_FLAG_RELIABLE);
            if (pkt && enet_peer_send(peer, 0, pkt) != 0) enet_packet_destroy(pkt);
        }

        ImGui::Separator();
        int contacts=0;
        for (size_t i=0;i<latest_snap.track_count;++i) if (latest_snap.tracks[i].solution != ContactSolution::Exact) ++contacts;
        ImGui::Text("Detected Contacts (%d):", contacts);
        ImGui::Text("Snapshot tracks: %u | In plot: %u", (unsigned)latest_snap.track_count, visible_tracks);
        ImGui::Checkbox("Enable unit inspector", &enable_inspector);
        if (!enable_inspector) { unit_window = false; focus_unit_window = false; }
        if (enable_inspector && selected_id && ImGui::Button("Show unit information")) {
            unit_window = true; focus_unit_window = true;
        }
        for (size_t i = 0; i < latest_snap.track_count; ++i) {
            const auto& t = latest_snap.tracks[i];
            if (t.solution != ContactSolution::Exact) ImGui::BulletText("%s (%.1f, %.1f nm)", t.label, t.x_nm, t.y_nm);
        }
        ImGui::End();

        if (unit_window && selected_id) {
            ImGui::SetNextWindowPos(ImVec2(map_w + 12.0f, 48.0f), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(std::max(1.0f, panel_w - 24.0f), std::max(1.0f, std::min(260.0f, win_h - 60.0f))), ImGuiCond_Always);
            if (focus_unit_window) {
                ImGui::SetNextWindowCollapsed(false);
                ImGui::SetNextWindowFocus();
                focus_unit_window = false;
            }
            if (ImGui::Begin("Unit Information###unit_inspector", &unit_window, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
                const auto& t = selected ? *selected : last_selected;
                ImGui::TextUnformatted(t.label);
                if (t.solution == ContactSolution::Exact)
                    ImGui::Text("Own-unit ID: %u", (unsigned)t.id);
                if (!selected) {
                    ImGui::TextUnformatted("Historical - not live");
                    if (historical != history.records.end()) {
                        ImGui::TextUnformatted(DisplayHistory::status(historical->second));
                        ImGui::Text("Last recorded: %.0f s",historical->second.time);
                    }
                }
                ImGui::Text("Position: %.2f, %.2f nm",t.x_nm,t.y_nm);
                ImGui::Text("Heading: %.0f | Speed: %.1f kt",t.heading_deg,t.speed_kts);
                if (t.solution == ContactSolution::Exact && selected) {
                    ImGui::Text("Hull: %d / %d DP",t.dp,t.max_dp);
                    ImGui::Text("Radar: %s",t.radar_active ? "ON" : "OFF / unavailable");
                    ImGui::Text("Primary: %u | Secondary: %u",(unsigned)t.missile_ammo,(unsigned)t.alt_missile_ammo);
                    ImGui::Text("Gun: %u | Chaff: %u",(unsigned)t.gun_ammo,(unsigned)t.chaff_count);
                }
            }
            ImGui::End();
        }
        ImGui::Render();
        int drawable_w = 0, drawable_h = 0;
        SDL_GL_GetDrawableSize(win, &drawable_w, &drawable_h);
        glViewport(0, 0, drawable_w, drawable_h);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(win);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    enet_host_destroy(client);
    enet_deinitialize();
    return 0;
}
