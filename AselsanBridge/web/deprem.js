// The ESP tags only live YM2UDM objects. No external service or extra polling.
const Quake=(()=>{
 'use strict';
 const id=x=>document.getElementById(x), slot=id('quakeSlot'), kiosk=!slot, key='ta1fm.ym2udm.v1';
 const dock=document.querySelector(kiosk?'aside':'.recentCard');
 const panel=document.createElement('section'),bar=document.createElement('div');
 panel.className='kart quakeCard';panel.hidden=bar.hidden=true;
 panel.innerHTML='<div class="qhead"><h2>Son depremler</h2><span id="qCount"></span><button id="qClose" aria-label="Ayrıntıları kapat">×</button></div><div id="qDetail"></div><div id="qRows"></div><small id="qNote"></small><div class="qFoot"><button id="qTest">Banner testi</button><small id="qDiag"></small></div>';
 bar.className='quakeBar';bar.setAttribute('role','alert');
 bar.innerHTML='<button id="qJump"></button><button id="qDismiss" aria-label="Uyarıyı kapat">×</button>';
 (slot||dock).appendChild(panel);document.body.appendChild(bar);
 let history=[],boot=null,enabled=false,floating=kiosk,opened=false,selected='',lastDraw='',lastSaved='',persistent=true;
 let active=null,timer,ig,map,seen=new Set(),min=30;
 const fmt=t=>new Date(t).toLocaleString('tr-TR',{timeZone:'Europe/Istanbul',day:'2-digit',month:'2-digit',hour:'2-digit',minute:'2-digit'});
 function stampTime(s,now){
   const d=new Date(now),a=+s.slice(0,2),b=+s.slice(2,4),c=+s.slice(4,6);
   if(!/^\d{6}[zh]$/i.test(s)||c>59)return null;
   const base=Date.UTC(d.getUTCFullYear(),d.getUTCMonth(),d.getUTCDate());
   let choices=[];
   if(s[6].toLowerCase()==='h'){
     if(a>23||b>59)return null;
     choices=[-1,0,1].map(j=>base+j*86400000+(a*3600+b*60+c)*1000);
   }else{
     if(!a||a>31||b>23)return null;
     choices=[-1,0,1].map(j=>Date.UTC(d.getUTCFullYear(),d.getUTCMonth()+j,a,b,c)).filter(t=>new Date(t).getUTCDate()===a);
   }
   return choices.sort((x,y)=>Math.abs(x-now)-Math.abs(y-now))[0]||null;
 }
 function parse(s,now){
   if(!s.udm||!s.o||!s.c||!Number.isFinite(s.lat)||!Number.isFinite(s.lon)||Math.abs(s.lat)>90||Math.abs(s.lon)>180||s.y<0||!Number.isFinite(s.y))return;
   const match=/^\s*M\s*=\s*([0-9](?:[.,]\d{1,2})?)(?:\s+(.+))?\s*$/i.exec(s.m||'');
   if(!match||/\b(?:DMR|HOTSPOT|MMDVM)\b/i.test(s.m))return;
   const mag=Number(match[1].replace(',','.')),at=now-1000*s.y;
   const stamp=stampTime(s.udm,at);
   return {key:s.c+'|'+s.lat+'|'+s.lon,name:s.c,place:(match[2]||'Konum adı yok').trim(),mag,lat:s.lat,lon:s.lon,via:s.udmRf?'RF':'APRS-IS',at,stamp};
 }
 const valid=x=>x&&typeof x.key==='string'&&typeof x.name==='string'&&typeof x.place==='string'&&[x.at,x.lat,x.lon,x.mag].every(Number.isFinite);
 function read(){
   try{const saved=JSON.parse(localStorage.getItem(key));return saved&&saved.boot===boot&&Array.isArray(saved.rows)?saved.rows.filter(valid).slice(0,15):[]}
   catch(e){persistent=false;return []}
 }
 function save(){
   const raw=JSON.stringify({boot,rows:history});
   if(raw===lastSaved)return;
   try{localStorage.setItem(key,raw);lastSaved=raw}catch(e){persistent=false}
 }
 function dismiss(){clearTimeout(timer);bar.hidden=true;active=null}
 function place(){
   const head=document.querySelector('header.ust');
   if(head)bar.style.setProperty('--quake-top',(head.offsetHeight+6)+'px');
 }
 window.addEventListener('resize',place);
 function test(){
   if(active&&!active.test){id("qDiag").textContent="Canlı uyarı varken test bekler.";return}
   if(floating){opened=false;draw()}
   show({test:true,at:Date.now()});
 }
 id('qTest').onclick=test;
 function show(x){
   place();
   dismiss();active=x;
   id('qJump').innerHTML=x.test?'<strong>TEST · GERÇEK DEPREM DEĞİL</strong><span>Yerel banner denemesi</span>':'<strong>'+(x.unverified?'YM2UDM PAKETİ':'DEPREM')+' · M'+x.mag.toFixed(1)+'</strong><span>'+A.esc(x.place)+'</span><small>'+fmt(x.at) +(x.unverified?' · Olay saati doğrulanamadı':'')+' · Ayrıntılar ›</small>';
   bar.hidden=false;
   if(x.test)timer=setTimeout(dismiss,8000);
 }
 function open(x){
   selected=x?x.key:'';opened=true;draw();
   if(kiosk)dock.scrollTop=0;
   if(floating){panel.scrollTop=0;id('qRows').scrollTop=0}
   if(!floating)panel.scrollIntoView({block:'center'});
   else id('qClose').focus({preventScroll:true});
 }
 function focus(x){
   if(!map||document.documentElement.classList.contains('harita-yok'))return;
   if(!kiosk){
     if(id('harita').hidden){id('harita').hidden=false;id('scope').hidden=true;id('toggleMap').textContent='Radar'}
     id('harita').scrollIntoView({block:'center'});
   }
   map.quakeFocus(x.lat,x.lon,'M'+x.mag.toFixed(1)+' · '+x.place,floating);
 }
 function draw(){
   panel.hidden=!enabled||(floating&&!opened);
   id('quakeOpen').hidden=!enabled||!floating;
   id('quakeOpen').setAttribute('aria-expanded',String(!panel.hidden));
   if(floating){id('quakeOpen').textContent='Depremler · '+history.length}
   if(panel.hidden)return;
   const x=history.find(y=>y.key===selected)||history[0];
   const km=x&&ig&&ig.konumAyarli?A.kmYaz(A.km(ig.lat,ig.lon,x.lat,x.lon)):'';
   const signature=JSON.stringify([history,selected,km,min,floating,persistent]);
   if(signature===lastDraw)return;
   lastDraw=signature;
   panel.classList.toggle('quakeFloat',floating);
   id('qClose').hidden=!floating;
   id('qCount').textContent='YM2UDM · '+history.length+'/15';
   id('qNote').textContent='Alınma saati (TSİ) · Uyarı eşiği M'+(min/10).toFixed(1)+' · Erken uyarı değildir.'+(persistent?'':' Tarayıcı depolaması kapalı.');
   const detail=id('qDetail'),rows=id('qRows');
   id('qDiag').textContent=x?'Uyarı · '+(x.reason||'Daha önce listelendi'):'Yeni paket bekleniyor';
   if(!x){detail.textContent='Henüz deprem nesnesi alınmadı.';rows.innerHTML='';return}
   detail.innerHTML='<div><b>M'+x.mag.toFixed(1)+' · '+A.esc(x.place)+'</b><small>'+A.esc(x.name)+' · '+A.esc(x.via)+' · '+fmt(x.at)+'</small><small>'+x.lat.toFixed(5)+'°, '+x.lon.toFixed(5)+'°'+(km?' · '+km+' uzakta':'')+'</small></div>';
   if(!document.documentElement.classList.contains('harita-yok')){
     const btn=document.createElement('button');btn.textContent='Haritada göster';btn.onclick=()=>focus(x);detail.appendChild(btn);
   }
   const scroll=rows.scrollTop;
   rows.innerHTML=history.map(y=>'<button aria-pressed="'+(y.key===x.key)+'"><b class="'+(y.mag>=5?'qHigh':y.mag>=4?'qMid':'')+'">M'+y.mag.toFixed(1)+'</b><span>'+A.esc(y.place)+'</span><small>'+fmt(y.at)+'</small></button>').join('');
   Array.from(rows.children).forEach((el,i)=>el.onclick=()=>{selected=history[i].key;draw();if(floating)focus(history[i]);rows.children[i].focus({preventScroll:true})});
   rows.scrollTop=scroll;
 }
 function wide(on){
   floating=on||kiosk;opened=false;
   const parent=on?id('liveBoard'):document.body;
   parent.appendChild(bar);(floating?dock:slot).appendChild(panel);
   lastDraw='';draw();
 }
 function acknowledge(){
   if(active&&!active.test){active.shown=false;save()}
   dismiss();
 }
 id('qJump').onclick=()=>{if(active&&!active.test)open(active);else dismiss()};
 id('qDismiss').onclick=acknowledge;
 id('qClose').onclick=()=>{opened=false;draw()};
 id('quakeOpen').onclick=()=>opened?id('qClose').click():open(history[0]);
 document.addEventListener('pointerdown',e=>{
   if(floating&&opened&&!panel.contains(e.target)&&!id('quakeOpen').contains(e.target)&&!bar.contains(e.target)){
     opened=false;draw();
   }
 },true);
 addEventListener('keydown',e=>{if(e.key==='Escape'&&opened&&floating){e.stopImmediatePropagation();opened=false;draw()}},true);
 function update(st,station,view){
   if(!Number.isInteger(st.boot))return;
   const now=Date.now(),reset=boot!==st.boot,initial=reset||!enabled;
   if(reset){dismiss();boot=st.boot;history=read();seen=new Set(history.map(x=>x.key));lastSaved='';opened=false;selected=''}
   map=view;ig=station;enabled=!!st.quakeOn;min=st.quakeMin;
   if(!enabled){opened=false;dismiss();if(reset)save();draw();return}
   if(active&&!active.test&&active.mag*10<min)acknowledge();
   let newest=null;
   const packets=st.k.filter(s=>s.udm).map(s=>parse(s,now)).filter(Boolean).sort((a,b)=>a.at-b.at);
   for(const x of packets){
     const old=history.find(y=>y.key===x.key);
     if(old){if(old.place!==x.place||old.mag!==x.mag){old.place=x.place;old.mag=x.mag}continue}
     if(seen.has(x.key))continue;
     seen.add(x.key);
     const age=now-x.at, delta=x.at-x.stamp;
     if(x.mag*10<min)x.reason='Eşik altında';
     else if(age>=300000)x.reason='Paket 5 dakikadan eski';
     else if(x.stamp&&delta>1800000)x.reason='APRS zamanı alımdan 30 dk önce veya daha eski';
     else if(x.stamp&&delta< -120000)x.reason='APRS zamanı ileride. Cihaz saatini kontrol edin.';
     else if(!x.stamp&&initial)x.reason='İlk okumada olay saati doğrulanamadı';
     else {
       x.unverified=!x.stamp;
       x.reason=x.unverified?'Yeni paket · olay saati doğrulanamadı':'Gösterildi';
       if(newest)newest.reason='Aynı anda daha yeni kayıt geldi';
       newest=x;
     }
     history.push(x);
   }
   history.sort((a,b)=>b.at-a.at);history.length=Math.min(15,history.length);
   if(seen.size>160)seen=new Set([...history,...packets].map(x=>x.key));
   if(selected&&!history.some(x=>x.key===selected))selected='';
   if(newest){for(const x of history)x.shown=x===newest}
   save();draw();
   if(newest)show(newest);
   else if(reset){
     const recent=history.find(x=>x.shown&&x.mag*10>=min&&now>=x.at);
     if(recent)show(recent);
   }
 }
 return {update,wide};
})();
