(() => {
  'use strict';
  const $=id=>document.getElementById(id),form=$('customer-form');
  let data=null,selected='',busy=false,polling=false,generation=0,signature='';
  const esc=x=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  const clock=n=>{
    if(n==null)return '—';
    const s=Math.round(n*60),day=Math.floor(s/86400);
    return (day?'第 '+(day+1)+' 天 ':'')+String(Math.floor(s/3600)%24).padStart(2,'0')+':'+String(Math.floor(s/60)%60).padStart(2,'0')+':'+String(s%60).padStart(2,'0');
  };
  const stateName=o=>!o.accepted?'未接单':o.cancelled!=null?'已取消':o.completed!=null?'已送达':o.service!=null?'正在交付':o.arrival!=null?'等待配送时段':o.pickup!=null?'配送途中':'车辆前往取货';
  const reason=text=>String(text).includes('capacity')?'货物量超出可行载重，车辆无法接单。':String(text).includes('window')?'未找到满足时间窗口的配送方案。':String(text).includes('unreachable')?'取货点或配送点不可达。':'系统未找到满足取货、载重和配送时间要求的方案。';
  function notice(text,error=false){$('customer-notice').textContent=text;$('customer-notice').classList.toggle('error',error);}
  function controls(){
    form.querySelector('button').disabled=busy||!data;
    $('customer-cancel').disabled=busy;$('customer-refresh').disabled=busy;
  }
  function map(o){
    const nodes=new Map(data.nodes.map(n=>[n.id,n])),xs=data.nodes.map(n=>n.x),ys=data.nodes.map(n=>n.y);
    const minX=Math.min(...xs),minY=Math.min(...ys),dx=Math.max(1,Math.max(...xs)-minX),dy=Math.max(1,Math.max(...ys)-minY);
    const p=n=>({x:48+(n.x-minX)/dx*704,y:440-(n.y-minY)/dy*390});
    let s='<svg viewBox="0 0 800 500" role="img" aria-label="取货地、目的地与当前配送车辆"><text x="20" y="25" font-size="13" fill="#67849b">模拟配送网络</text>';
    for(const e of data.edges){
      const a=p(nodes.get(e.from_id)),b=p(nodes.get(e.to_id));
      s+='<line x1="'+a.x+'" y1="'+a.y+'" x2="'+b.x+'" y2="'+b.y+'" stroke="'+(e.traffic_status==='congested'?'#d6a1a1':'#ccd9e5')+'" stroke-width="1.5"/>';
    }
    for(const n of data.nodes){
      const a=p(n),pickup=n.id===o.pickup_node_id,dest=n.id===o.destination;
      s+='<circle cx="'+a.x+'" cy="'+a.y+'" r="'+(pickup||dest?9:4)+'" fill="'+(dest?'#d68b3a':pickup?'#157c72':'#f8fbfe')+'" stroke="#95acbf" stroke-width="1"/>';
      if(pickup||dest)s+='<text x="'+(a.x+(a.x>650?-16:16))+'" y="'+(a.y+5)+'" text-anchor="'+(a.x>650?'end':'start')+'" font-size="15" fill="#284b66" style="paint-order:stroke;stroke:#f5f8fb;stroke-width:4px">'+(pickup?'取货 ':'送达 ')+esc(n.id)+'</text>';
    }
    const v=data.vehicles.find(v=>v.id===o.vehicle_id);
    if(v&&o.cancelled==null&&o.completed==null){
      const a=p(v),color=v.id==='V01'?'#3477de':'#dc8b38';
      s+='<g data-customer-car="'+esc(v.id)+'"><circle cx="'+a.x+'" cy="'+a.y+'" r="15" fill="'+color+'" stroke="white" stroke-width="3"/><text x="'+(a.x<80?a.x+23:a.x-23)+'" y="'+(a.x<80?a.y-24:a.y+5)+'" text-anchor="'+(a.x<80?'start':'end')+'" font-size="16" fill="'+color+'" style="paint-order:stroke;stroke:#f5f8fb;stroke-width:4px">'+esc(v.id)+'</text><text x="'+a.x+'" y="'+(a.y+5)+'" text-anchor="middle" font-size="12" fill="white">车</text></g>';
    }
    $('customer-map').innerHTML=s+'</svg>';
    $('customer-location').textContent=v&&o.completed==null&&o.cancelled==null?(v.from_id?v.id+' 当前行驶在 '+v.from_id+' → '+v.to_id:v.id+' 当前位于 '+v.node_id):o.completed!=null?'此订单已完成配送。':o.cancelled!=null?'订单已取消，车辆继续执行其他任务。':'等待系统接单后显示配送车辆。';
  }
  function render(){
    $('customer-clock').textContent=clock(data.time);
    const key=JSON.stringify(data.nodes.map(n=>[n.id,n.type]));
    if(key!==signature){
      for(const [field,items] of [['pickup_node_id',data.nodes.filter(n=>['warehouse','transfer_station'].includes(n.type))],['destination',data.nodes.filter(n=>n.type==='delivery_point')]]){
        const previous=form.elements[field].value;
        form.elements[field].innerHTML=items.map(n=>'<option value="'+esc(n.id)+'">'+esc(n.id)+(n.type==='warehouse'?' · 仓库':n.type==='transfer_station'?' · 中转站':' · 配送点')+'</option>').join('');
        if(items.some(n=>n.id===previous))form.elements[field].value=previous;
      }
      signature=key;
    }
    const orders=[...data.orders].reverse();
    if(!orders.some(o=>o.id===selected))selected=orders[0]?.id||'';
    $('customer-count').textContent=orders.length+' 单';
    $('customer-orders').innerHTML=orders.length?orders.map(o=>'<button class="customer-order" data-id="'+esc(o.id)+'" aria-pressed="'+(o.id===selected)+'"><strong>'+esc(o.id)+'<span>'+stateName(o)+'</span></strong><small>'+esc(o.pickup_node_id)+' → '+esc(o.destination)+' · '+o.quantity+' kg</small></button>').join(''):'<p class="hint">尚无客户端订单，调度台初始订单不显示在这里。</p>';
    const o=orders.find(o=>o.id===selected);
    $('customer-empty').hidden=!!o;$('customer-detail').hidden=!o;
    if(!o){controls();return;}
    $('customer-summary').innerHTML='<h3>'+esc(o.id)+' · '+stateName(o)+'</h3><div class="summary-row"><span>'+esc(o.pickup_node_id)+' → '+esc(o.destination)+' · '+o.quantity+' kg</span><strong>'+esc(o.vehicle_id||'暂无车辆')+'</strong></div><p class="hint">配送窗口 '+clock(o.window?.earliest)+' — '+clock(o.window?.latest)+(o.late_minutes>0?' · 实际迟到 '+o.late_minutes.toFixed(1)+' 分钟':'')+'</p>';
    map(o);
    const stages=[[o.submitted_at,'订单已提交']];
    if(!o.accepted)stages.push([o.submitted_at,'系统未接单。'+reason(o.reason)]);
    else{
      stages.push([o.submitted_at,'系统已分配 '+o.vehicle_id]);
      if(o.cancelled!=null)stages.push([o.cancelled,'取货前取消，未产生处罚']);
      else{stages.push([o.pickup,'已在 '+o.pickup_node_id+' 取货'],[o.service,'开始交付'],[o.completed,'配送完成']);}
    }
    $('customer-timeline').innerHTML=stages.map(([time,text])=>'<li class="'+(time==null?'pending':'')+'"><time>'+clock(time)+'</time>'+esc(time==null?'等待 · '+text:text)+'</li>').join('');
    $('customer-eta').textContent=o.accepted&&o.completed==null&&o.cancelled==null?'预计开始交付 '+clock(o.estimated_service):o.completed!=null?'实际送达 '+clock(o.completed):'';
    $('customer-cancel').hidden=!(o.accepted&&o.cancelled==null&&o.pickup==null&&o.completed==null);
    $('customer-cancel-note').textContent=o.accepted&&o.pickup!=null&&o.completed==null?'货物已取，不再支持取消。':'';
    controls();
  }
  async function refresh(){
    if(polling||busy)return;
    polling=true;const version=generation;
    try{
      const r=await fetch('/api/customer/state'),s=await r.json();
      if(!r.ok||!s.ok)throw Error(s.error||'连接失败');
      if(version!==generation||busy)return;
      const changed=data&&data.run_id!==s.run_id;
      if(changed){selected='';notice('调度台已重新开始仿真，当前展示新一轮订单。');}
      else if(!data)notice('已连接调度系统，可提交订单。仿真暂停时，车辆位置保持不变。');
      else if($('customer-connection').textContent.includes('连接中断'))notice('连接已恢复，物流状态已同步。');
      data=s;render();$('customer-connection').textContent='已连接 · 自动同步';
    }catch(error){$('customer-connection').textContent='连接中断，正在重试';notice('暂时无法连接调度系统，当前保留上次快照。',true);}
    finally{polling=false;}
  }
  async function mutate(cmd,extra){
    if(busy)return;
    busy=true;generation++;controls();
    try{
      const r=await fetch('/api/command',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({cmd,...extra})}),s=await r.json();
      if(!r.ok||!s.ok)throw Error('请求未完成，请检查地点、重量或配送期限。');
      if(cmd==='client_insert'){
        selected=s.insertion.id;
        $('customer-result').textContent=s.insertion.accepted?'订单 '+selected+' 已接受，分配给 '+s.insertion.vehicle_id+'。':'订单 '+selected+' 未被接受。'+reason(s.insertion.reason);
        notice(s.insertion.accepted?'下单成功，物流状态将自动更新。':'本次未接单，可以调整货物量或送达期限。',!s.insertion.accepted);
      }else notice(s.cancellation.accepted?'订单已取消，未产生处罚。':'取消未成功，订单可能已经取货，请查看最新状态。',!s.cancellation.accepted);
    }catch(error){notice(error.message,true);}
    finally{busy=false;controls();await refresh();}
  }
  form.onsubmit=e=>{
    e.preventDefault();if(!data||!form.reportValidity())return;
    mutate('client_insert',{order:{pickup_node_id:form.elements.pickup_node_id.value,destination:form.elements.destination.value,quantity:Number(form.elements.quantity.value),priority:form.elements.priority.value,deadline_after:Number(form.elements.deadline_after.value)}});
  };
  $('customer-orders').onclick=e=>{const b=e.target.closest('[data-id]');if(b){selected=b.dataset.id;render();}};
  $('customer-cancel').onclick=()=>mutate('client_cancel',{id:selected});
  $('customer-refresh').onclick=refresh;
  setInterval(()=>{if(!document.hidden)refresh();},1000);
  window.addEventListener('focus',refresh);
  refresh();
})();
