// SVG coordinates. A label never moves its station.
function placeCalls(points, selected, font, height) {
  const used=[{x:288,y:0,w:24,h:24}], boxes=[];
  const h=font+9;
  const order=points.map((p,i)=>i).sort((a,b)=>
    (b===selected)-(a===selected)||Number(!!points[b].home)-Number(!!points[a].home)||a-b);
  for(const i of order) {
    if(boxes.length >= (font>18?8:15)) break;
    const p=points[i], w=Math.ceil(font*.62*p.id.length)+12;
    if(!p.id) continue;
    let best=null, score=Infinity;
    for(let row=0; row<=5; row++){
      for(const sign of row?[1,-1]:[1]){
        const y=Math.round(p.y-h/2+sign*row*(h+3));
        if(y<4 || y+h>height-4) continue;
        for(const offset of [11,-11-w,-w/2,40,-40-w,72,-72-w,...(i===selected||p.home?[5-p.x,595-w-p.x]:[])]){
          const x=Math.round(p.x+offset);
          if(x<5 || x+w>595) continue;
          const ex=Math.max(x,Math.min(x+w,p.x)), ey=Math.max(y,Math.min(y+h,p.y));
          const cost=Math.hypot(p.x-ex,p.y-ey)+row*2+Math.abs(ex-x-w/2)*.025;
          if(cost>=score || (cost>112 && i!==selected && !p.home)) continue;
          if(used.some(q=>x<q.x+q.w+3 && x+w+3>q.x && y<q.y+q.h+3 && y+h+3>q.y)) continue;
          if(points.some(q=>q.x>x-9 && q.x<x+w+9 && q.y>y-9 && q.y<y+h+9)) continue;
          best={i,x,y,w,h,ex,ey}; score=cost;
        }
      }
    }
    if(best){used.push(best);boxes.push(best)}
  }
  return boxes;
}
function drawCalls(el,points,selected,height,pick){
  const esc=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
  const font=(el.ownerSVGElement?.clientWidth||600)<450?22:15;
  const boxes=placeCalls(points,selected,font,height);
  const color=i=>points[i].home||selected===i?'#ffc170':points[i].rf?'#65ead0':'#84baff';
  let svg=boxes.map(({i,ex,ey})=>'<line x1="'+points[i].x+'" y1="'+points[i].y+'" x2="'+ex+'" y2="'+ey+'" stroke="'+color(i)+'" stroke-width="1.3" opacity=".8"/>').join('');
  svg+=points.map(({x,y,id,tip},i)=>'<g data-pt="'+i+'" style="cursor:pointer"><title>'+esc(tip||id)+'</title><circle cx="'+x+'" cy="'+y+'" r="10" fill="'+color(i)+'" opacity=".14"/><circle cx="'+x+'" cy="'+y+'" r="4.6" fill="'+color(i)+'"/></g>').join('');
  if(points[selected]) svg+='<circle cx="'+points[selected].x+'" cy="'+points[selected].y+'" r="8" stroke="#ffc170" stroke-width="2" fill="none" pointer-events="none"/>';
  svg+=boxes.map(({i,x,y,w,h})=>'<g data-pt="'+i+'" style="cursor:pointer"><title>'+esc(points[i].tip||points[i].id)+'</title><rect x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" rx="5" fill="#09161f" fill-opacity=".94" stroke="'+color(i)+'" stroke-opacity="'+(i===selected?1:.24)+'"/><text x="'+(x+6)+'" y="'+(y+h/2+font*.34)+'" font-size="'+font+'" font-family="monospace" textLength="'+(w-12)+'" lengthAdjust="spacingAndGlyphs" fill="'+(i===selected||points[i].home?'#ffc170':'#fff')+'">'+esc(points[i].id)+'</text></g>').join('');
  el.innerHTML=svg;
  el.onclick=e=>{const g=e.target.closest('[data-pt]'); if(g) pick(Number(g.dataset.pt))};
  return boxes.length;
}
