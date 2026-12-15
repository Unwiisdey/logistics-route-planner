(() => {
  'use strict';
  const $=id=>document.getElementById(id),form=$('incident-form');
  let data=null,busy=false,roadsKey='';
  const esc=x=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  const remaining=n=>Math.max(0,n).toFixed(1)+' 分钟';
  function message(text){$('incident-result').textContent=text;}
  async function request(cmd,args){
    if(busy)return null;
    busy=true;window.fleetUI.stop();
    try{return await window.fleetUI.command(cmd,args);}
    finally{busy=false;}
  }
  function render(state){
    data=state;const active=(data.incidents||[]).filter(e=>e.active),rain=active.find(e=>e.kind==='rain');
    $('map').classList.toggle('raining',!!rain);
    $('weather-label').textContent=rain?'暴雨中 · 剩余 '+remaining(rain.end-data.time):'晴好天气';
    $('weather-label').classList.toggle('rain-badge',!!rain);
    const key=JSON.stringify(data.edges.filter(e=>e.traffic_status!=='closed').map(e=>e.id));
    if(key!==roadsKey){
      const previous=form.elements.road_id.value;
      form.elements.road_id.innerHTML=data.edges.filter(e=>e.traffic_status!=='closed').map(e=>'<option value="'+esc(e.id)+'">'+esc(e.id+' · '+e.from_id+' → '+e.to_id)+'</option>').join('');
      form.elements.road_id.value=data.edges.some(e=>e.id===previous)?previous:data.edges.some(e=>e.id==='E010')?'E010':form.elements.road_id.options[0]?.value||'';
      roadsKey=key;
    }
    const ended=(data.incidents||[]).filter(e=>!e.active).slice(-5).reverse();
    $('incident-list').innerHTML=[...active,...ended].map(e=>'<div class="incident-entry" data-incident="'+esc(e.id)+'"><strong>'+esc(e.id)+' · '+(e.kind==='rain'?'全城暴雨':'道路事故 · '+esc(e.road_id))+'</strong><span>耗时 ×'+e.multiplier+'</span><span>'+(e.active?'剩余 '+remaining(e.end-data.time):e.end_reason==='expired'?'已到期恢复':'已提前解除')+'</span>'+(e.active?'<button data-end="'+esc(e.id)+'">提前解除</button>':'')+'</div>').join('')||'<p class="muted">暂无突发事件，可在上方创建。</p>';
    for(const o of data.orders){
      if(!o.accepted||o.cancelled!=null||o.pickup!=null||o.completed!=null)continue;
      const row=Array.from($('orders').children).find(r=>r.dataset.order===o.id);
      if(row){const b=document.createElement('button');b.textContent='取消订单';b.dataset.cancel=o.id;b.className='cancel-order';row.children[4].append(b);}
    }
  }
  form.elements.kind.onchange=()=>{$('incident-road-label').hidden=form.elements.kind.value!=='accident';};
  form.onsubmit=async e=>{
    e.preventDefault();if(!data||!form.reportValidity())return;
    const kind=form.elements.kind.value,road=kind==='accident'?form.elements.road_id.value:'';
    if((data.incidents||[]).some(i=>i.active&&i.kind===kind&&(kind==='rain'||i.road_id===road))){message('该事件已生效，可等待到期或先提前解除。');return;}
    const r=await request('incident_start',{kind,road_id:road,duration:Number(form.elements.duration.value)});
    message(r?'事件已生效，未来道路采用更新耗时，当前在途耗时保持锁定。':'事件未创建，请查看上方原因。');
  };
  $('incident-list').onclick=async e=>{const b=e.target.closest('[data-end]');if(b){const r=await request('incident_end',{id:b.dataset.end});message(r?'已移除此事件影响，保留其他事件与背景路况。':'解除未完成。');}};
  $('orders').addEventListener('click',async e=>{
    const b=e.target.closest('[data-cancel]');if(!b)return;
    const r=await request('cancel_order',{id:b.dataset.cancel});
    message(r?.cancellation?.accepted?'订单已取消，未取货，无处罚。已有货物和车辆当前位置保持不变。':'取消失败，仅支持尚未取货的订单，已取消或已装车的订单无法再次取消。');
  });
  window.fleetEvents={render};
})();
