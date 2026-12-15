(() => {
  'use strict';
  const $=id=>document.getElementById(id), nf=$('ed-node-form'), ef=$('ed-edge-form');
  const clone=x=>JSON.parse(JSON.stringify(x));
  const esc=x=>String(x).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  const storageKey='logistics-network-draft-v1';
  let draft=null, selected=null, start=null, bounds=null, dirty=false, busy=false, drag=null, edgeDraft=null;
  function message(text,error=false){$('ed-result').textContent=text;$('ed-result').classList.toggle('error',error);}
  function mark(){dirty=true;message('草稿已修改，尚未应用到配送系统。');}
  function validate(n){
    if(!n || n.schema_version!==1 || !Array.isArray(n.nodes)||!Array.isArray(n.edges)||!n.nodes.length||n.nodes.length>300||n.edges.length>2000)throw Error('需要 schema_version=1，1～300 个节点，至多 2000 条道路。');
    const ids=new Set(), roads=new Set(), pairs=new Set();
    for(const v of n.nodes){
      if(typeof v.id!=='string'||!v.id.trim()||new TextEncoder().encode(v.id).length>40||ids.has(v.id)||!['warehouse','delivery_point','transfer_station'].includes(v.type)||!Number.isFinite(v.x)||!Number.isFinite(v.y)||Math.abs(v.x)>10000||Math.abs(v.y)>10000)throw Error('节点编号、类型或坐标无效，编号不可重复且不超过 40 字节，坐标范围为 -10000～10000 km。');
      ids.add(v.id);
    }
    for(const e of n.edges){
      const pair=JSON.stringify([e.from_id,e.to_id]);
      if(typeof e.id!=='string'||!e.id.trim()||new TextEncoder().encode(e.id).length>40||roads.has(e.id)||pairs.has(pair)||!ids.has(e.from_id)||!ids.has(e.to_id)||e.from_id===e.to_id||!['distance','time','cost'].every(k=>Number.isFinite(e[k])&&e[k]>=0)||!['clear','congested','closed'].includes(e.traffic_status))throw Error('道路编号、端点或权重无效，不允许自环、重复道路或负权重。');
      roads.add(e.id);pairs.add(pair);
    }
  }
  function setDraft(n){
    validate(n);draft=clone(n);selected={kind:'node',id:draft.nodes[0].id};start=null;edgeDraft=null;fit();render();
  }
  function fit(){
    const xs=draft.nodes.map(n=>n.x),ys=draft.nodes.map(n=>n.y),x=Math.min(...xs),y=Math.min(...ys);
    bounds={x,y,w:Math.max(1,Math.max(...xs)-x),h:Math.max(1,Math.max(...ys)-y)};
  }
  function pos(n){return {x:65+(n.x-bounds.x)/bounds.w*870,y:530-(n.y-bounds.y)/bounds.h*460};}
  function point(event){
    const svg=$('ed-map').querySelector('svg'),p=new DOMPoint(event.clientX,event.clientY).matrixTransform(svg.getScreenCTM().inverse());
    const x=Math.max(25,Math.min(975,p.x)),y=Math.max(30,Math.min(550,p.y));
    return {x:Math.round((bounds.x+(x-65)/870*bounds.w)*1000)/1000,y:Math.round((bounds.y+(530-y)/460*bounds.h)*1000)/1000};
  }
  function options(items){return items.map(([v,t])=>'<option value="'+esc(v)+'">'+esc(t)+'</option>').join('');}
  function draw(){
    const nodes=new Map(draft.nodes.map(n=>[n.id,n]));
    let s='<svg viewBox="0 0 1000 600" aria-label="路网草稿"><defs><marker id="ed-arrow" viewBox="0 0 8 8" refX="7" refY="4" markerWidth="6" markerHeight="6" orient="auto"><path d="M0 0L8 4L0 8" fill="#71859b"/></marker></defs>';
    for(const e of draft.edges){
      const a=pos(nodes.get(e.from_id)),b=pos(nodes.get(e.to_id)),dx=b.x-a.x,dy=b.y-a.y,len=Math.hypot(dx,dy)||1,nx=-dy/len*4,ny=dx/len*4;
      const inset=Math.min(17,len/3),ux=dx/len,uy=dy/len;
      const path='M'+(a.x+nx+ux*inset)+' '+(a.y+ny+uy*inset)+' L'+(b.x+nx-ux*inset)+' '+(b.y+ny-uy*inset);
      s+='<path d="'+path+'" fill="none" stroke="'+(selected?.kind==='edge'&&selected.id===e.id?'#177b73':e.traffic_status==='closed'?'#bd555d':'#9eafc2')+'" stroke-width="'+(selected?.kind==='edge'&&selected.id===e.id?4:1.8)+'" marker-end="url(#ed-arrow)"/><path d="'+path+'" fill="none" stroke="transparent" stroke-width="14" data-edge="'+esc(e.id)+'"><title>'+esc(e.id)+' · '+esc(e.from_id)+' → '+esc(e.to_id)+'</title></path>';
    }
    for(const n of draft.nodes){
      const p=pos(n),active=selected?.kind==='node'&&selected.id===n.id||start===n.id;
      s+='<g data-node="'+esc(n.id)+'"><circle cx="'+p.x+'" cy="'+p.y+'" r="'+(active?13:10)+'" fill="'+(n.type==='warehouse'?'#bad1ec':n.type==='transfer_station'?'#f1cf9d':'#fff')+'" stroke="'+(active?'#13776c':'#7c94ad')+'" stroke-width="2"/><text x="'+p.x+'" y="'+(p.y+29)+'" text-anchor="middle" font-size="15" fill="#2f4961">'+esc(n.id)+'</text></g>';
    }
    $('ed-map').innerHTML=s+'</svg>';
  }
  function render(){
    draw();$('ed-count').textContent=draft.nodes.length+' 节点 / '+draft.edges.length+' 有向道路'+(dirty?' · 未应用':'');
    $('ed-node-list').innerHTML=options(draft.nodes.map(n=>[n.id,n.id]));
    $('ed-edge-list').innerHTML=options(draft.edges.map(e=>[e.id,e.id+' · '+e.from_id+' → '+e.to_id]));
    const node=selected?.kind==='node'?draft.nodes.find(n=>n.id===selected.id):null;
    const edge=selected?.kind==='edge'?draft.edges.find(e=>e.id===selected.id):edgeDraft;
    nf.hidden=!node;ef.hidden=!edge;$('ed-delete').disabled=!selected;
    $('ed-title').textContent=node?'节点属性':edge?'道路属性':'选择节点或道路';
    if(node){$('ed-node-list').value=node.id;for(const k of ['id','type','x','y'])nf.elements[k].value=node[k];}
    if(edge){
      for(const k of ['from_id','to_id'])ef.elements[k].innerHTML=options(draft.nodes.map(n=>[n.id,n.id]));
      for(const k of ['id','from_id','to_id','distance','time','cost','traffic_status'])ef.elements[k].value=edge[k];
      ef.elements.reverse.disabled=!edgeDraft;ef.elements.reverse.checked=false;
      if(!edgeDraft)$('ed-edge-list').value=edge.id;
    }
    $('ed-delete').textContent=node?'删除选中节点':'删除选中道路';
  }
  function unique(prefix,list){let i=1;while(list.some(x=>x.id===prefix+i))i++;return prefix+i;}
  function select(kind,id){selected={kind,id};edgeDraft=null;render();}
  function nodeClick(id){
    if($('ed-mode').value==='connect'){
      if(!start){start=id;message('已选起点 '+id+'，请点击终点。');draw();return;}
      if(start===id){message('起点终点不能相同。',true);return;}
      const a=draft.nodes.find(n=>n.id===start),b=draft.nodes.find(n=>n.id===id);
      const dist=Math.round(Math.hypot(a.x-b.x,a.y-b.y)*1000)/1000;
      edgeDraft={id:unique('EDIT',draft.edges),from_id:start,to_id:id,distance:dist,time:Math.round(dist/.5*1000)/1000,cost:Math.round(dist*.85*1000)/1000,traffic_status:'clear'};
      start=null;selected=null;render();message('请确认道路属性并保存。新增道路可勾选同时创建反向道路。');
    }else select('node',id);
  }
  $('ed-map').addEventListener('pointerdown',e=>{
    const hit=e.target.closest('[data-node]');
    if(hit&&$('ed-mode').value==='select'){
      drag={id:hit.dataset.node,x:e.clientX,y:e.clientY,moved:false};$('ed-map').setPointerCapture(e.pointerId);select('node',drag.id);
    }
  });
  $('ed-map').addEventListener('pointermove',e=>{
    if(!drag||Math.hypot(e.clientX-drag.x,e.clientY-drag.y)<4&&!drag.moved)return;
    drag.moved=true;const n=draft.nodes.find(n=>n.id===drag.id),p=point(e);
    n.x=Math.max(-10000,Math.min(10000,p.x));n.y=Math.max(-10000,Math.min(10000,p.y));
    nf.elements.x.value=n.x;nf.elements.y.value=n.y;draw();
  });
  $('ed-map').addEventListener('pointerup',e=>{
    if(drag){const moved=drag.moved;drag=null;if(moved){mark();render();return;}}
    const hit=document.elementFromPoint(e.clientX,e.clientY)?.closest('[data-node],[data-edge]');
    if(hit?.dataset.node){nodeClick(hit.dataset.node);return;}
    if(hit?.dataset.edge){select('edge',hit.dataset.edge);return;}
    if($('ed-mode').value==='add'){
      const p=point(e),id=unique('N',draft.nodes);draft.nodes.push({id,type:'delivery_point',...p,demand:0,time_window:null});mark();select('node',id);
    }
  });
  $('ed-map').addEventListener('pointercancel',()=>{if(drag?.moved)mark();drag=null;});
  $('ed-mode').onchange=()=>{start=null;$('ed-hint').textContent=$('ed-mode').selectedOptions[0].textContent;draw();};
  $('ed-node-list').onchange=e=>select('node',e.target.value);
  $('ed-edge-list').onchange=e=>select('edge',e.target.value);
  nf.onsubmit=e=>{
    e.preventDefault();
    try{
      const next=clone(draft),n=next.nodes.find(n=>n.id===selected.id),old=n.id;
      for(const k of ['id','type'])n[k]=nf.elements[k].value.trim();
      for(const k of ['x','y'])n[k]=Number(nf.elements[k].value);
      for(const road of next.edges){if(road.from_id===old)road.from_id=n.id;if(road.to_id===old)road.to_id=n.id;}
      validate(next);draft=next;selected.id=n.id;mark();fit();render();
    }catch(err){message(err.message,true);}
  };
  ef.onsubmit=e=>{
    e.preventDefault();
    try{
      const next=clone(draft),edge={};
      for(const k of ['id','from_id','to_id','traffic_status'])edge[k]=ef.elements[k].value.trim();
      for(const k of ['distance','time','cost'])edge[k]=Number(ef.elements[k].value);
      if(edgeDraft){next.edges.push(edge);if(ef.elements.reverse.checked)next.edges.push({...edge,id:unique('EDIT',next.edges),from_id:edge.to_id,to_id:edge.from_id});}
      else next.edges[next.edges.findIndex(e=>e.id===selected.id)]=edge;
      validate(next);draft=next;edgeDraft=null;selected={kind:'edge',id:edge.id};mark();render();
    }catch(err){message(err.message,true);}
  };
  $('ed-delete').onclick=()=>{
    if(!selected)return;
    if(selected.kind==='node'){
      if(selected.id==='W01'){message('W01 为出发仓库，请保留。',true);return;}
      if(draft.nodes.length===1)return;
      draft.nodes=draft.nodes.filter(n=>n.id!==selected.id);draft.edges=draft.edges.filter(e=>e.from_id!==selected.id&&e.to_id!==selected.id);
    }else draft.edges=draft.edges.filter(e=>e.id!==selected.id);
    selected={kind:'node',id:draft.nodes[0].id};mark();render();
  };
  async function load(){
    const r=await window.fleetUI.command('network');if(!r)return;
    try{setDraft(r.network);dirty=false;render();message('已读取当前已应用地图。编辑草稿不会改变车辆运行状态。');}catch(err){message(err.message,true);}
  }
  function page(editor){
    window.fleetUI.stop();$('dispatch-view').hidden=editor;$('editor-view').hidden=!editor;
    for(const [id,active] of [['nav-dispatch',!editor],['nav-editor',editor]]){$(id).classList.toggle('selected',active);if(active)$(id).setAttribute('aria-current','page');else $(id).removeAttribute('aria-current');}
    if(editor&&!draft)load();
  }
  $('nav-dispatch').onclick=()=>page(false);$('nav-editor').onclick=()=>page(true);
  $('ed-reload').onclick=load;
  for(const cmd of ['check','apply'])$('ed-'+cmd).onclick=async()=>{
    if(busy)return;
    try{
      validate(draft);busy=true;
      for(const b of $('editor-view').querySelectorAll('button,input,select'))b.disabled=true;
      const r=await window.fleetUI.command('network_'+cmd,{network:clone(draft)});
      if(!r){message('地图未应用，原仿真保留。'+$('notice').textContent,true);return;}
      if(cmd==='apply'){setDraft(r.network);dirty=false;render();}
      message(cmd==='apply'?'地图已应用并重新开始仿真。本轮手动订单已清除，可返回调度台向新节点派单。':'地图检查通过：结构有效、所有节点可往返 W01、初始订单可分配。');
    }catch(err){message(err.message,true);}
    finally{busy=false;for(const b of $('editor-view').querySelectorAll('button,input,select'))b.disabled=false;if(draft)render();}
  };
  $('ed-local').onclick=()=>{try{validate(draft);localStorage.setItem(storageKey,JSON.stringify(draft));message('已保存本机草稿。再次打开编辑器可恢复。');}catch(err){message('保存失败：'+err.message,true);}};
  $('ed-restore').onclick=()=>{try{const s=localStorage.getItem(storageKey);if(!s)throw Error('本机尚无草稿');setDraft(JSON.parse(s));mark();}catch(err){message(err.message,true);}};
  $('ed-export').onclick=()=>{
    try{
      validate(draft);const url=URL.createObjectURL(new Blob([JSON.stringify(draft,null,2)],{type:'application/json'})),a=document.createElement('a');
      a.href=url;a.download='network-custom.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);message('已导出草稿，是否可用于配送请点击“检查地图”。');
    }catch(err){message(err.message,true);}
  };
  $('ed-import').onchange=async e=>{
    try{const f=e.target.files[0];if(!f)return;if(f.size>500000)throw Error('文件不得超过 500 KB');setDraft(JSON.parse(await f.text()));mark();message('已导入草稿，请检查后应用。');}
    catch(err){message('导入失败：'+err.message,true);}finally{e.target.value='';}
  };
})();
