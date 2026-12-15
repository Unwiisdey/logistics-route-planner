(() => {
  'use strict';
  const $=id=>document.getElementById(id), esc=x=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  let response=null,graph=null,node='T01',edge=null,busy=false;
  const number=x=>x===null?'—':Number(x).toLocaleString('zh-CN',{maximumFractionDigits:3});
  const label=t=>t.kind==='return'?'返仓 '+t.node_id:(t.kind==='pickup'?'取 ':'送 ')+t.order_id+' · '+t.node_id;
  function status(text,error=false){$('ds-message').textContent=text;$('ds-message').classList.toggle('error',error);}
  async function refresh(step=false){
    if(busy)return;
    busy=true;for(const id of ['ds-refresh','ds-step','ds-source','ds-metric'])$(id).disabled=true;
    try{
      const draft=$('ds-source').value==='draft'?window.networkEditor.getDraft():null;
      if($('ds-source').value==='draft'&&!draft){status('请先进入地图编辑读取或编辑草稿，再返回此处。当前保留上次快照。',true);return;}
      if(step&&!await window.fleetUI.command('advance',{minutes:1}))return;
      const r=await window.fleetUI.command('inspect',{metric:$('ds-metric').value,...(draft?{network:draft}:{})});
      if(!r){status('读取失败，保留上次快照。'+$('notice').textContent,true);return;}
      response=r;graph=draft||{nodes:r.nodes,edges:r.edges};
      if(!graph.nodes.some(n=>n.id===node)){node=graph.nodes[0]?.id||'';edge=null;}
      if(!graph.edges.some(e=>e.id===edge))edge=null;
      render();status((draft?'地图草稿 · 尚未应用，任务队列仍属于当前运行车队':'当前运行路网')+' · 图与队列均为最近一次读取的快照，点击刷新可同步其他页面的操作。');
    }catch(err){status('读取失败：'+err.message,true);}
    finally{busy=false;for(const id of ['ds-refresh','ds-step','ds-source','ds-metric'])$(id).disabled=false;}
  }
  function select(from,road=null){node=from;edge=road;render();}
  function draw(){
    const selected=graph.edges.find(e=>e.id===edge), nodes=new Map(graph.nodes.map(n=>[n.id,n]));
    if(!nodes.size){$('ds-map').innerHTML='空图';return;}
    const xs=graph.nodes.map(n=>n.x),ys=graph.nodes.map(n=>n.y),loX=Math.min(...xs),loY=Math.min(...ys),dx=Math.max(1,Math.max(...xs)-loX),dy=Math.max(1,Math.max(...ys)-loY);
    const p=n=>({x:55+(n.x-loX)/dx*790,y:490-(n.y-loY)/dy*420});
    let s='<svg viewBox="0 0 900 550" aria-label="点击节点和出边与邻接表矩阵联动"><defs><marker id="ds-arrow" refX="7" refY="4" viewBox="0 0 8 8" markerWidth="6" markerHeight="6" orient="auto"><path d="M0 0L8 4L0 8" fill="#147b72"/></marker></defs>';
    for(const e of graph.edges){
      const a=p(nodes.get(e.from_id)),b=p(nodes.get(e.to_id)),x=b.x-a.x,y=b.y-a.y,len=Math.hypot(x,y)||1,off=4,inset=Math.min(15,len/3);
      const path='M'+(a.x-y/len*off+x/len*inset)+' '+(a.y+x/len*off+y/len*inset)+' L'+(b.x-y/len*off-x/len*inset)+' '+(b.y+x/len*off-y/len*inset);
      const active=e.from_id===node;
      s+='<path d="'+path+'" fill="none" stroke="'+(e.id===edge?'#9456b8':active?'#147b72':e.traffic_status==='congested'?'#bd6167':'#c6d2df')+'" stroke-width="'+(e.id===edge?4:active?2.7:1)+'" '+(active?'marker-end="url(#ds-arrow)"':'')+'/><path data-ds-edge="'+esc(e.id)+'" d="'+path+'" fill="none" stroke="transparent" stroke-width="13"><title>'+esc(e.id)+' · '+esc(e.from_id)+' → '+esc(e.to_id)+'</title></path>';
    }
    for(const n of graph.nodes){
      const a=p(n),active=n.id===node,target=selected?.to_id===n.id;
      s+='<g data-ds-node="'+esc(n.id)+'"><circle cx="'+a.x+'" cy="'+a.y+'" r="'+(active||target?11:7)+'" fill="'+(active?'#147b72':target?'#e7d7f3':n.type==='warehouse'?'#bed4ec':'#fff')+'" stroke="'+(active||target?'#147b72':'#819ab4')+'" stroke-width="2"/><text x="'+a.x+'" y="'+(a.y+23)+'" text-anchor="middle" fill="#304c66" font-size="13">'+esc(n.id)+'</text></g>';
    }
    $('ds-map').innerHTML=s+'</svg>';
    $('ds-map-note').textContent=(response.inspection.source==='draft'?'草稿':'运行路网')+' · '+graph.nodes.length+' 节点 · '+graph.edges.length+' 有向边';
  }
  function render(){
    if(!response)return;
    const view=response.inspection,metric=view.metric,ids=view.node_ids;
    $('ds-node').innerHTML=ids.map(id=>'<option>'+esc(id)+'</option>').join('');$('ds-node').value=node;
    draw();
    const row=view.adjacency.find(r=>r.from_id===node),selected=graph.edges.find(e=>e.id===edge);
    $('ds-selection').textContent=selected?selected.from_id+' → '+selected.to_id+' · '+selected.id+' · '+number(selected[metric]):node+' 的全部出边（'+(row?.edges.length||0)+' 条）';
    $('ds-list').innerHTML='<p class="ds-origin">'+esc(node)+' → 出边数组</p>'+(row?.edges.length?row.edges.map(e=>'<button class="ds-adj '+(e.id===edge?'active':'')+'" data-adj="'+esc(e.id)+'"><strong>'+esc(e.to_id)+'</strong><span>'+esc(e.id)+'</span><span>'+number(e[metric])+(e.traffic_status==='closed'?' · 已关闭':e.traffic_status==='congested'?' · 拥堵':'')+'</span></button>').join(''):'<p class="muted">此节点没有出边。</p>');
    const subset=ids.filter(id=>id===node||graph.edges.some(e=>e.from_id===node&&e.to_id===id||e.to_id===node&&e.from_id===id));
    const full=$('ds-all').checked&&ids.length<=80;
    if(ids.length>80)$('ds-all').checked=false;
    $('ds-all').disabled=ids.length>80;
    $('ds-all').parentElement.title=ids.length>80?'超过 80 个节点时使用局部矩阵，避免页面过大':'';
    const shown=full?ids:[node,...subset.filter(id=>id!==node)].filter(Boolean).slice(0,12),index=new Map(ids.map((id,i)=>[id,i]));
    $('ds-matrix').innerHTML='<table><caption>'+(full?'全图矩阵':shown.length+' 节点局部矩阵')+' · '+esc(metric==='distance'?'距离 / km':metric==='time'?'耗时 / 分钟':'费用 / 元')+'</caption><thead><tr><th>起点 ↓ / 终点 →</th>'+shown.map(id=>'<th class="'+(id===node?'ds-highlight':'')+'">'+esc(id)+'</th>').join('')+'</tr></thead><tbody>'+shown.map(from=>'<tr><th class="'+(from===node?'ds-highlight':'')+'">'+esc(from)+'</th>'+shown.map(to=>{
      const value=view.matrix[index.get(from)][index.get(to)],closed=graph.edges.some(e=>e.from_id===from&&e.to_id===to&&e.traffic_status==='closed');
      return '<td class="'+(from===node?'ds-row ':'')+(selected?.from_id===from&&selected?.to_id===to?'ds-cell-selected':'')+'"><button data-from="'+esc(from)+'" data-to="'+esc(to)+'" aria-label="'+esc(from+' 到 '+to+' '+(value===null?'无直接边':value)+(closed?' 已关闭':''))+'">'+number(value)+(closed?' ×':'')+'</button></td>';
    }).join('')+'</tr>').join('')+'</tbody></table>';
    const mins=Math.floor(response.time);
    $('ds-clock').textContent='当前车队 '+(mins>=1440?'第 '+(Math.floor(mins/1440)+1)+' 天 ':'')+String(Math.floor(mins/60)%24).padStart(2,'0')+':'+String(mins%60).padStart(2,'0')+(view.source==='draft'?' · 与草稿独立':'');
    $('ds-queues').innerHTML=response.vehicles.map(v=>'<article class="ds-vehicle"><h3>'+esc(v.id)+' · 完成 '+v.delivered+' / '+v.total_orders+' 单</h3><p class="muted">'+esc(v.status==='unloading'?'当前卸货服务锁定':v.status==='waiting'?'等待时间窗口，当前服务锁定':v.status==='driving'?'行驶中，当前道路完成后执行后续任务':'空闲')+'</p><div class="ds-tasks">'+(v.tasks.length?v.tasks.map((t,i)=>'<button data-target="'+esc(t.node_id)+'" class="ds-task '+(!i?'ds-front':'')+'"><small>'+(!i?'队首 / 当前目标':'待执行')+'</small>'+esc(label(t))+'</button>').join(''):'<span class="muted">队列为空，车辆已返仓。</span>')+'</div></article>').join('');
  }
  $('ds-node').onchange=e=>select(e.target.value);
  $('ds-list').onclick=e=>{const b=e.target.closest('[data-adj]');if(b)select(node,b.dataset.adj);};
  $('ds-map').onclick=e=>{
    const hit=e.target.closest('[data-ds-node],[data-ds-edge]');if(!hit)return;
    if(hit.dataset.dsNode)select(hit.dataset.dsNode);
    else{const road=graph.edges.find(x=>x.id===hit.dataset.dsEdge);select(road.from_id,road.id);}
  };
  $('ds-matrix').onclick=e=>{
    const b=e.target.closest('[data-from]');if(!b)return;
    const road=graph.edges.find(x=>x.from_id===b.dataset.from&&x.to_id===b.dataset.to);
    select(b.dataset.from,road?.id||null);
    if(!road)$('ds-selection').textContent=b.dataset.from===b.dataset.to?'对角线表示节点到自身的 0，不代表自环道路。':b.dataset.from+' → '+b.dataset.to+' 没有直接道路。';
  };
  $('ds-queues').onclick=e=>{const b=e.target.closest('[data-target]');if(b){if(graph.nodes.some(n=>n.id===b.dataset.target))select(b.dataset.target);else status('该车队任务地点不在当前草稿中，请切换到运行路网。',true);}};
  $('ds-all').onchange=render;$('ds-source').onchange=()=>refresh();$('ds-metric').onchange=()=>refresh();
  $('ds-refresh').onclick=()=>refresh();$('ds-step').onclick=()=>refresh(true);
  $('nav-structures').onclick=()=>window.fleetUI.showPage('structures');
  window.addEventListener('fleet-page',e=>{if(e.detail==='structures')refresh();});
})();
