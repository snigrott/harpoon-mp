(() => {
"use strict";
const $=id=>document.getElementById(id);
let ws=null,snapshot=null,selectedContact=null,selectedOwnship="",connected=false;
const TRACK_SYMBOL_SCALE=1.15; // Uniform 15% enlargement for all 2525 track symbols.
const colors={1:"#4ca9ef",2:"#62c994",3:"#ed6666",0:"#e7c76d"};
const solutions=["Exact","Bearing only","Passive fix","Radar track","Active sonar"];
const affiliations=["Unknown","Friendly","Neutral","Hostile"];
const domains=["Unknown","Surface","Air","Subsurface"];
const own=t=>t.solution===0&&!t.missile&&t.side===$("side").value.toUpperCase();
const byId=id=>snapshot?.tracks.find(t=>String(t.id)===String(id));
function status(state,message){$("connectionText").textContent=message||state;$("lamp").className="lamp "+(state==="joined"?"online":state==="error"?"error":"");}
function send(obj){obj.api_version=1;if(ws&&ws.readyState===WebSocket.OPEN)ws.send(JSON.stringify(obj));}
function connect(){if(ws){ws.onclose=null;ws.close();}snapshot=null;selectedContact=null;selectedOwnship="";connected=false;refresh();const scheme=location.protocol==="https:"?"wss":"ws";ws=new WebSocket(scheme+"://"+location.host+"/ws");status("connecting","Opening gateway connection…");ws.onopen=()=>{status("connecting","Gateway connected · joining side");send({type:"join",side:$("side").value});};ws.onmessage=e=>{let m;try{m=JSON.parse(e.data)}catch{return}if(m.type==="status")status(m.state,m.message);if(m.type==="error"){status("error",m.message);event(m.message)}if(m.type==="join_result"){connected=!!m.accepted;status(connected?"joined":"error",m.reason+(m.protocol?" · protocol "+m.protocol:""));if(!connected)event("Join rejected: "+m.reason)}if(m.type==="snapshot"){snapshot=m;if(!selectedOwnship||!own(byId(selectedOwnship)))selectedOwnship=(snapshot.tracks.find(own)||{}).id?.toString()||"";if(selectedContact&&!byId(selectedContact))selectedContact=null;refresh()}if(m.type==="event")event(m.text,m.sequence);if(m.type==="command_result"&&!m.accepted)event("Order rejected: "+m.reason)};ws.onclose=()=>{connected=false;status("disconnected","Gateway disconnected");refresh()};ws.onerror=()=>status("error","WebSocket connection error");}
function event(text,seq){const li=document.createElement("li"),tm=document.createElement("span");tm.className="time";tm.textContent="T+"+(snapshot?snapshot.sim_time_sec.toFixed(1):"—");li.append(tm,document.createTextNode(text));if(seq)li.title="Event sequence "+seq;$("events").prepend(li);while($("events").children.length>100)$("events").lastChild.remove();}
function distance(t){const o=byId(selectedOwnship);return Math.hypot((t.x_nm||0)-(o?.x_nm||0),(t.y_nm||0)-(o?.y_nm||0))}
function typeName(t){return t.missile?"Missile":t.submarine?"Submarine":t.aircraft?"Aircraft":domains[t.domain]||"Contact"}
function refresh(){
 const tracks=snapshot?.tracks||[],ownships=tracks.filter(own);const extent=tracks.filter(t=>t.solution!==1).reduce((m,t)=>Math.max(m,Math.hypot(t.x_nm||0,t.y_nm||0)),40);$("plot").dataset.range=String(Math.max(50,Math.min(300,Math.ceil((extent+10)/10)*10)));
 $("simClock").textContent="T+ "+(snapshot?snapshot.sim_time_sec.toFixed(1):"0.0")+" s";
 $("trackCount").textContent=snapshot?(snapshot.truncated?snapshot.track_count+" / "+snapshot.total_visible_tracks+" tracks":"Picture received"):"No picture";
 $("trackTotal").textContent=tracks.length+" tracks";
 const ownSelect=$("ownship"),old=selectedOwnship;ownSelect.innerHTML="";
 ownships.forEach(t=>{const o=document.createElement("option");o.value=String(t.id);o.textContent=(t.label||("UNIT "+t.id))+" · "+typeName(t);ownSelect.append(o)});
 if(old&&ownships.some(t=>String(t.id)===old))ownSelect.value=old;else if(ownships.length)ownSelect.value=String(ownships[0].id);
 selectedOwnship=ownSelect.value||"";const ship=byId(selectedOwnship);
 $("ownshipSummary").textContent=ship?(ship.label||"Own unit")+" · "+ship.dp+"/"+ship.max_dp+" DP · "+(ship.astern?"-":"")+ship.speed_kts.toFixed(1)+" kt (ordered "+ship.ordered_speed_kts.toFixed(0)+(ship.sea_limited?", rough sea allows "+ship.speed_limit_kts.toFixed(0):"")+") · HDG "+ship.heading_deg.toFixed(0)+"° (ordered "+ship.ordered_heading_deg.toFixed(0)+"°)"+(ship.submarine&&ship.thermal_layer_m>0?" · layer "+ship.thermal_layer_m+" m":"")+(ship.cavitating?" · CAVITATING":"")+(ship.power_out?" · NO POWER":"")+(ship.fire_pct?" · FIRE "+ship.fire_pct+"%":"")+(ship.flood_pct?" · FLOODING "+ship.flood_pct+"%":""):"No friendly unit in this picture.";
 if(ship&&!navigationEdited){const course=Math.round(ship.ordered_heading_deg)%360;$("speed").min=ship.aircraft||ship.submarine?0:-30;$("speed").max=ship.aircraft?1000:60;$("heading").value=course;$("speed").value=Math.round(ship.ordered_speed_kts);$("headingValue").textContent=String(course).padStart(3,"0")+"°";$("speedValue").textContent=Math.round(ship.ordered_speed_kts)+" kt";$("helm").value=String(ship.helm);$("helm").disabled=ship.aircraft;}
 const el=$("elevation"),canMove=!!(ship&&ship.elevation_controllable);el.disabled=!canMove;
 if(canMove){const k=ship.submarine?1:1/0.3048;el.step="any";el.min=ship.submarine?0:Math.ceil(ship.min_elevation_m*k);el.max=Math.floor(ship.submarine?-ship.min_elevation_m:ship.max_elevation_m*k);
  if(document.activeElement!==el&&!elevationEdited)el.value=Math.round(Math.abs(ship.ordered_elevation_m)*k);
  $("elevationLabel").textContent=(ship.submarine?"Depth, now ":"Altitude, now ")+Math.round(Math.abs(ship.elevation_m)*k)+(ship.submarine?" m":" ft");
 }else{el.value="";$("elevationLabel").textContent="Depth / altitude"}
 const selected=tracks.find(t=>String(t.id)===String(selectedContact));
 $("contactSummary").textContent=selected?(selected.label||"Contact")+" · "+typeName(selected)+" · "+(solutions[selected.solution]||"Unknown solution")+" · "+(selected.classified?"Classified":"Unclassified")+(selected.emitter?" · Emitter: "+selected.emitter:"")+(selected.solution!==0&&selected.elevation_known?" · about "+Math.round(selected.elevation_m/0.3048/100)*100+" ft":""):"Select a contact on the plot or list.";
 $("affiliation").value=selected?String(selected.affiliation):"0";$("tracks").innerHTML="";
 tracks.forEach(t=>{const tr=document.createElement("tr");if(String(t.id)===String(selectedContact))tr.className="selected";const vals=[t.label||String(t.id),typeName(t),affiliations[t.affiliation]||"Unknown",solutions[t.solution]||"Unknown",t.solution===1?"—":distance(t).toFixed(1)+" nm",t.motion_known?t.heading_deg.toFixed(0)+"°":"—",t.motion_known?t.speed_kts.toFixed(1)+" kt":"—"];vals.forEach(v=>{const td=document.createElement("td");td.textContent=v;tr.append(td)});tr.onclick=()=>{selectedContact=String(t.id);refresh()};$("tracks").append(tr)});
 if(!tracks.length){const tr=document.createElement("tr"),td=document.createElement("td");td.colSpan=7;td.className="empty";td.textContent="Waiting for a side picture…";tr.append(td);$("tracks").append(tr)}
 const weapon=$("weapon");weapon.innerHTML="";(ship?.weapons||[]).filter(w=>w.type===1||w.type===4).forEach(w=>{const o=document.createElement("option");o.value=w.id;o.textContent=w.name+" · "+w.ammo+"/"+w.max_ammo+(w.ready?"":" · unavailable");weapon.append(o)});
 if(!weapon.options.length){const o=document.createElement("option");o.value="0";o.textContent="No missiles or torpedoes";weapon.append(o)}
 const enabled=connected&&!!ship;const canTarget=enabled&&!!selected&&selected.solution!==0;const selectedWeapon=(ship?.weapons||[]).find(w=>String(w.id)===String(weapon.value));$("sendNav").disabled=!enabled;$("chaff").disabled=!(enabled&&ship.chaff_count>0);$("sendEmcon").disabled=!enabled;const downBearing=!!selected&&selected.fcs===1&&!!selectedWeapon?.bearing_only_launch;$("fire").textContent=downBearing?"Fire down bearing":"Fire weapon";$("fire").title=downBearing?"Range unknown: the seeker may lock any ship along the bearing":"";$("fire").disabled=!(canTarget&&selectedWeapon&&selectedWeapon.ready&&selectedWeapon.ammo>0&&(selected.fcs>=2||downBearing));$("gun").disabled=!(canTarget&&ship.gun_ammo>0);$("setAffiliation").disabled=!(connected&&selected&&selected.solution!==0);draw();
}
function draw(){
 const canvas=$("plot"),rect=canvas.getBoundingClientRect(),dpr=window.devicePixelRatio||1;canvas.width=Math.max(1,Math.floor(rect.width*dpr));canvas.height=Math.max(1,Math.floor(rect.height*dpr));const c=canvas.getContext("2d");c.scale(dpr,dpr);const w=rect.width,h=rect.height;c.fillStyle="#09131b";c.fillRect(0,0,w,h);
 const range=Math.max(50,Math.min(300,Number(canvas.dataset.range)||100)),scale=Math.min(w,h)*.44/range,cx=w/2,cy=h/2;c.strokeStyle="#203442";c.lineWidth=1;
 for(let r=10;r<=range;r+=10){c.beginPath();c.arc(cx,cy,r*scale,0,Math.PI*2);c.stroke();if(r%20===0){c.fillStyle="#587080";c.font="10px system-ui";c.fillText(r+" nm",cx+4,cy-r*scale+12)}}
 c.beginPath();c.moveTo(cx,0);c.lineTo(cx,h);c.moveTo(0,cy);c.lineTo(w,cy);c.stroke();c.fillStyle="#8193a1";c.font="10px system-ui";c.fillText("N",cx+5,13);c.fillText("E",w-15,cy-6);
 for(const t of snapshot?.tracks||[]){
  if(t.solution===1){const ox=cx+(t.bearing_origin_x_nm||0)*scale,oy=cy-(t.bearing_origin_y_nm||0)*scale,ang=(90-(t.bearing_deg||0))*Math.PI/180;c.save();c.translate(ox,oy);c.rotate((t.bearing_deg||0)*Math.PI/180);c.strokeStyle=colors[t.affiliation]||colors[0];c.setLineDash([5,5]);c.beginPath();c.moveTo(0,0);c.lineTo(0,-range*scale);c.stroke();c.restore();continue}
  const x=cx+(t.x_nm||0)*scale,y=cy-(t.y_nm||0)*scale;if(x<-20||x>w+20||y<-20||y>h+20)continue;const affiliation=t.solution===0?1:t.affiliation,color=colors[affiliation]||colors[0];c.save();c.translate(x,y);c.scale(TRACK_SYMBOL_SCALE,TRACK_SYMBOL_SCALE);c.rotate((t.heading_deg||0)*Math.PI/180);c.strokeStyle=color;c.fillStyle=color;c.lineWidth=1.6;
  c.beginPath();if(t.missile){c.moveTo(0,-9);c.lineTo(5,6);c.lineTo(0,3);c.lineTo(-5,6);c.closePath();c.stroke();}else{
   if(affiliation===1){c.rect(-9,-9,18,18);}else if(affiliation===3){c.moveTo(0,-11);c.lineTo(10,0);c.lineTo(0,11);c.lineTo(-10,0);c.closePath();}else if(affiliation===2){c.rect(-9,-9,18,18);}else{c.arc(0,0,9,0,Math.PI*2);}
   c.stroke();c.beginPath();if(t.aircraft){c.moveTo(0,-6);c.lineTo(5,5);c.lineTo(0,3);c.lineTo(-5,5);c.closePath();}else if(t.submarine){c.arc(0,0,4,0,Math.PI*2);}else{c.moveTo(-5,1);c.lineTo(5,1);c.moveTo(0,-5);c.lineTo(0,5);}c.stroke();
  }c.restore();
  if(String(t.id)===String(selectedContact)){c.strokeStyle="#fff";c.beginPath();c.arc(x,y,15,0,Math.PI*2);c.stroke()}c.fillStyle=color;c.font="10px system-ui";c.fillText(t.label||String(t.id),x+10,y-8);
 }
 const ownship=byId(selectedOwnship);if(ownship){const x=cx+(ownship.x_nm||0)*scale,y=cy-(ownship.y_nm||0)*scale;c.strokeStyle="#fff";c.setLineDash([3,3]);c.beginPath();c.arc(x,y,15,0,Math.PI*2);c.stroke();c.setLineDash([])}
}
let elevationEdited=false,navigationEdited=false;
function order(extra={}){const ship=byId(selectedOwnship);if(!ship)return;send(Object.assign({type:"command",controlled_id:String(ship.id),heading_deg:ship.ordered_heading_deg,speed_kts:ship.ordered_speed_kts},extra))}
$("connect").onclick=connect;$("side").onchange=()=>{if(ws)ws.close();connect()};$("elevation").oninput=()=>{elevationEdited=true};$("ownship").onchange=()=>{elevationEdited=navigationEdited=false;selectedOwnship=$("ownship").value;refresh()};$("weapon").onchange=refresh;
$("helm").onchange=()=>{navigationEdited=true};$("heading").oninput=()=>{navigationEdited=true;$("headingValue").textContent=String($("heading").value).padStart(3,"0")+"°"};$("speed").oninput=()=>{navigationEdited=true;$("speedValue").textContent=$("speed").value+" kt"};
$("sendNav").onclick=()=>{const ship=byId(selectedOwnship),el=$("elevation");const extra={};if(ship&&ship.elevation_controllable&&elevationEdited&&el.value!=="")extra.elevation_m=ship.submarine?-Number(el.value):Number(el.value)*0.3048;if(navigationEdited){extra.heading_deg=Number($("heading").value);extra.speed_kts=Number($("speed").value);if(!ship.aircraft&&Number($("helm").value)!==ship.helm)extra.helm=Number($("helm").value)}elevationEdited=navigationEdited=false;order(extra)};$("fire").onclick=()=>{if(selectedContact)order({action:"fire_missile",weapon_slot:Number($("weapon").value),target_handle:String(selectedContact)})};$("gun").onclick=()=>{if(selectedContact)order({action:"gun",target_handle:String(selectedContact)})};$("chaff").onclick=()=>order({action:"chaff"});$("sendEmcon").onclick=()=>order({emcon_order:Number($("emcon").value)});
$("setAffiliation").onclick=()=>{if(selectedContact)order({affiliation:{handle:String(selectedContact),value:Number($("affiliation").value)}})};
$("plot").onclick=e=>{const rect=$("plot").getBoundingClientRect(),w=rect.width,h=rect.height,range=Math.max(50,Math.min(300,Number($("plot").dataset.range)||100)),scale=Math.min(w,h)*.44/range;let best=null,bestD=18;for(const t of snapshot?.tracks||[]){if(t.solution===1)continue;const x=w/2+(t.x_nm||0)*scale,y=h/2-(t.y_nm||0)*scale,d=Math.hypot(e.clientX-rect.left-x,e.clientY-rect.top-y);if(d<bestD){best=t;bestD=d}}if(best){selectedContact=String(best.id);refresh()}};
window.addEventListener("resize",draw);connect();
})();