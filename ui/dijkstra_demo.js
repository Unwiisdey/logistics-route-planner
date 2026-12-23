(() => {
  'use strict';
  const $=id=>document.getElementById(id),esc=x=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  let trace=null,index=0,rows=new Map(),queue=[],settled=new Set(),current='',road='',changed='',last=null,busy=false;
  const fmt=n=>n==null?'∞':Number(n).toLocaleString('zh-CN',{maximumFractionDigits:6});
  function message(text,error=false){$('dj-message').textContent=text;$('dj-message').classList.toggle('error',error);}
  function invalidate(){
    trace=null;index=0;$('dj-next').disabled=true;
    for(const id of ['dj-map','dj-table','dj-queue','dj-result','dj-progress','dj-last-pop'])$(id).innerHTML='';
    message('选择已更新，点击“开始 / 重新开始”读取新快照。');
  }
  async function loadOptions(){
    if(busy)return;
    busy=true;
    for(const id of ['dj-source-kind','dj-source','dj-target','dj-metric','dj-start','dj-next'])$(id).disabled=true;
    try{
      let nodes;
      if($('dj-source-kind').value==='draft'){
        const d=window.networkEditor.getDraft();if(!d)throw Error('请先在地图编辑中读取或创建草稿。');nodes=d.nodes;
      }else{
        const r=await fetch('/api/state'),d=await r.json();if(!r.ok||!d.ok)throw Error('当前路网读取失败');nodes=d.nodes;
      }
      let selectionChanged=false;
      for(const id of ['dj-source','dj-target']){
        const old=$(id).value;
        $(id).innerHTML=nodes.map(n=>'<option value="'+esc(n.id)+'">'+esc(n.id)+'</option>').join('');
        $(id).value=nodes.some(n=>n.id===old)?old:nodes.some(n=>n.id===(id==='dj-source'?'W01':'D18'))?(id==='dj-source'?'W01':'D18'):nodes[0]?.id||'';
        if(old&&old!==$(id).value)selectionChanged=true;
      }
      if(selectionChanged)invalidate();
    }catch(error){invalidate();$('dj-source').innerHTML='';$('dj-target').innerHTML='';message(error.message,true);}
    finally{
      busy=false;for(const id of ['dj-source-kind','dj-source','dj-target','dj-metric'])$(id).disabled=false;
      $('dj-start').disabled=!$('dj-source').options.length;$('dj-next').disabled=!trace||index>=trace.events.length;
    }
  }
  async function start(){
    if(busy)return;
    window.fleetUI.stop();busy=true;
    for(const id of ['dj-start','dj-source-kind','dj-source','dj-target','dj-metric','dj-next'])$(id).disabled=true;
    try{
      const draft=$('dj-source-kind').value==='draft'?window.networkEditor.getDraft():null;
      if($('dj-source-kind').value==='draft'&&!draft)throw Error('请先读取地图草稿。');
      const r=await fetch('/api/command',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({cmd:'dijkstra_trace',source:$('dj-source').value,target:$('dj-target').value,metric:$('dj-metric').value,...(draft?{network:draft}:{})})}),d=await r.json();
      if(!r.ok||!d.ok)throw Error(d.error||'无法生成过程记录');
      trace=d.trace;index=0;queue=[];settled=new Set();current='';road='';changed='';last=null;
      rows=new Map(trace.nodes.map(n=>[n.id,{distance:null,from:'',road:''}]));
      next();
    }catch(error){invalidate();message('演示未开始：'+error.message,true);}
    finally{
      busy=false;for(const id of ['dj-start','dj-source-kind','dj-source','dj-target','dj-metric'])$(id).disabled=false;
      $('dj-next').disabled=!trace||index>=trace.events.length;
    }
  }
  function next(){
    if(!trace||index>=trace.events.length)return;
    const e=trace.events[index++];last=e;road=e.road;changed='';
    const rank=new Map(trace.nodes.map((n,i)=>[n.id,i]));
    switch(e.kind){
      case 'initialize':
        rows.get(e.node).distance=0;queue.push({node:e.node,value:0});message('初始化起点 '+e.node+' 为 0，其余为 ∞，将起点加入最小堆。');break;
      case 'pop':
        queue.sort((a,b)=>a.value-b.value||rank.get(a.node)-rank.get(b.node));
        if(queue[0]?.node!==e.node||queue[0]?.value!==e.value){invalidate();message('过程记录与候选列表不一致，请重新开始。',true);return;}
        queue.shift();current=e.node;message('取出最小候选 '+e.node+'，累计权重 '+fmt(e.value)+'。');break;
      case 'settle':
        settled.add(e.node);current=e.node;message('确定节点 '+e.node+' 的最短值为 '+fmt(e.value)+'。');break;
      case 'skip':
        message('跳过过期候选 '+e.node+'（'+fmt(e.value)+'），它已有更短值 '+fmt(e.previous)+'。');break;
      case 'check':
        message('检查 '+e.from+' → '+e.node+'（'+e.road+'），候选值 '+fmt(e.value)+'，当前最短值 '+fmt(e.previous)+'。');break;
      case 'relax':
        rows.set(e.node,{distance:e.value,from:e.from,road:e.road});queue.push({node:e.node,value:e.value});changed=e.node;
        message('发现更短路径，更新 '+e.node+' 为 '+fmt(e.value)+'，前驱设为 '+e.from+'，新候选加入最小堆。');break;
      case 'keep':message('候选值 '+fmt(e.value)+' 没有严格小于 '+fmt(e.previous)+'，保持 '+e.node+' 原值。');break;
      case 'overflow':message('跳过道路 '+e.road+'，累计权重超过数值范围，保留其他可行搜索。');break;
      case 'finish':message('终点已确定，根据前驱关系重建完整路径。其他未确定节点的数值仍为暂定值。');break;
      case 'unreachable':message('候选队列已空，终点不可达。');break;
    }
    queue.sort((a,b)=>a.value-b.value||rank.get(a.node)-rank.get(b.node));
    render();
  }
  function render(){
    if(!trace)return;
    const done=index===trace.events.length,final=done&&trace.result.reachable,unit=trace.metric==='distance'?'km':trace.metric==='time'?'分钟':'元';
    $('dj-progress').textContent=(trace.source_kind==='draft'?'草稿快照':'运行路网快照')+' · '+trace.source+' → '+trace.target+' · '+unit+' · 第 '+index+' / '+trace.events.length+' 步';
    $('dj-next').disabled=done||busy;
    $('dj-queue').innerHTML=queue.length?queue.map(q=>'<li class="'+(rows.get(q.node).distance!==q.value?'dj-stale':'')+'"><strong>'+esc(q.node)+'</strong><span>'+fmt(q.value)+(rows.get(q.node).distance!==q.value?' · 过期候选':'')+'</span></li>').join(''):'<li class="muted">候选队列为空</li>';
    $('dj-last-pop').textContent=last?.kind==='pop'||last?.kind==='skip'?'刚取出的候选 '+last.node+' · '+fmt(last.value)+(last.kind==='skip'?'（已跳过）':''):'';
    $('dj-table').innerHTML=trace.nodes.map(n=>{
      const r=rows.get(n.id);
      return '<tr data-dj-row="'+esc(n.id)+'" class="'+(n.id===changed?'dj-changed':n.id===current?'dj-current':'')+'"><th>'+esc(n.id)+'</th><td>'+fmt(r.distance)+'</td><td>'+esc(r.from||'—')+'</td><td>'+esc(r.road||'—')+'</td><td>'+(settled.has(n.id)?'已确定':r.distance!=null?'待确定':'尚未到达')+'</td></tr>';
    }).join('');
    $('dj-result').innerHTML=done?(final?'<div class="dj-final"><strong>'+esc(trace.result.nodes.join(' → '))+'</strong><p>总距离 '+fmt(trace.result.distance)+' km · 总耗时 '+fmt(trace.result.time)+' 分钟 · 总费用 '+fmt(trace.result.cost)+' 元</p></div>':'<p class="dj-final">终点不可达，没有可返回的路径。</p>'):'';
    const ns=new Map(trace.nodes.map(n=>[n.id,n])),xs=trace.nodes.map(n=>n.x),ys=trace.nodes.map(n=>n.y),x=Math.min(...xs),y=Math.min(...ys),w=Math.max(1,Math.max(...xs)-x),h=Math.max(1,Math.max(...ys)-y);
    const p=n=>({x:55+(n.x-x)/w*790,y:490-(n.y-y)/h*420});
    const pathRoads=new Set(final?trace.result.roads:[]);
    let s='<svg viewBox="0 0 900 550" role="img" aria-label="Dijkstra 搜索过程与最终路径"><defs><marker id="dj-arrow" viewBox="0 0 8 8" refX="7" refY="4" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0 0L8 4L0 8" fill="context-stroke"/></marker></defs>';
    for(const e of trace.edges){
      const a=p(ns.get(e.from_id)),b=p(ns.get(e.to_id)),dx=b.x-a.x,dy=b.y-a.y,len=Math.hypot(dx,dy)||1,off=4,inset=Math.min(15,len/3);
      const path='M'+(a.x-dy/len*off+dx/len*inset)+' '+(a.y+dx/len*off+dy/len*inset)+' L'+(b.x-dy/len*off-dx/len*inset)+' '+(b.y+dx/len*off-dy/len*inset);
      s+='<path d="'+path+'" fill="none" stroke="'+(pathRoads.has(e.id)?'#3477de':road===e.id?'#dd8c2b':'#c0cfdc')+'" stroke-width="'+(pathRoads.has(e.id)||road===e.id?4:1.2)+'" '+(e.traffic_status==='closed'?'stroke-dasharray="5 4"':'marker-end="url(#dj-arrow)"')+'><title>'+esc(e.id)+' · '+esc(e.from_id)+' → '+esc(e.to_id)+' · '+fmt(e[trace.metric])+' '+unit+(e.traffic_status==='closed'?' · 关闭':'')+'</title></path>';
    }
    const finalNodes=new Set(final?trace.result.nodes:[]);
    for(const n of trace.nodes){
      const a=p(n),c=finalNodes.has(n.id)?'#3477de':current===n.id?'#dd8c2b':settled.has(n.id)?'#187e6d':'#8fa7bc';
      s+='<g data-dj-node="'+esc(n.id)+'"><circle cx="'+a.x+'" cy="'+a.y+'" r="'+(current===n.id||finalNodes.has(n.id)?11:7)+'" fill="'+(settled.has(n.id)||current===n.id||finalNodes.has(n.id)?c:'#fff')+'" stroke="'+c+'" stroke-width="2"/><text x="'+a.x+'" y="'+(a.y+24)+'" text-anchor="middle" font-size="14" fill="#304c66">'+esc(n.id)+'</text></g>';
    }
    $('dj-map').innerHTML=s+'</svg>';
    const active=$('dj-table').querySelector(changed?'tr.dj-changed':'tr.dj-current');
    if(active){
      const container=$('dj-table').closest('.table-scroll'),a=active.getBoundingClientRect(),b=container.getBoundingClientRect();
      if(a.top<b.top+45)container.scrollTop+=a.top-b.top-45;
      else if(a.bottom>b.bottom)container.scrollTop+=a.bottom-b.bottom;
    }
  }
  function mode(demo){
    window.fleetUI.stop();$('ds-overview').hidden=demo;$('dijkstra-demo').hidden=!demo;
    for(const [id,active] of [['ds-overview-tab',!demo],['ds-dijkstra-tab',demo]]){$(id).classList.toggle('selected',active);$(id).setAttribute('aria-pressed',String(active));}
    if(demo)loadOptions();
  }
  $('ds-overview-tab').onclick=()=>mode(false);$('ds-dijkstra-tab').onclick=()=>mode(true);
  $('dj-source-kind').onchange=()=>{invalidate();loadOptions();};
  for(const id of ['dj-source','dj-target','dj-metric'])$(id).onchange=invalidate;
  $('dj-start').onclick=start;$('dj-next').onclick=next;
  window.addEventListener('fleet-page',e=>{if(e.detail==='structures'&&!$('dijkstra-demo').hidden)loadOptions();});
})();
