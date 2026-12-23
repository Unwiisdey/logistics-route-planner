const {chromium}=require(process.env.DEMO_PLAYWRIGHT||'playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
(async()=>{
 const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined,headless:true});
 const page=await browser.newPage({viewport:{width:1440,height:1100}});
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 const call=async(cmd,extra={})=>await (await page.request.post('http://127.0.0.1:8765/api/command',{data:{cmd,...extra}})).json();
 const settings=(await call('state')).settings;
 const complete=async()=>await page.evaluate(()=>{
  let n=0;while(!document.getElementById('dj-next').disabled&&n++<5000)document.getElementById('dj-next').click();
  return n;
 });
 const start=async()=>{
  await page.locator('#dj-start').click();
  await page.waitForFunction(()=>!document.getElementById('dj-start').disabled&&document.querySelector('#dj-table tr'));
 };
 try{
  await call('configure',{settings:{traffic_enabled:false}});
  const before=await call('state');
  const expected=await call('dijkstra_trace',{source:'W01',target:'D18',metric:'distance'});
  assert(expected.ok);assert(expected.trace.result.reachable);
  for(const metric of ['distance','time','cost']){
   const r=await call('dijkstra_trace',{source:'W01',target:'D18',metric});
   assert(r.ok&&r.trace.result.reachable);assert.equal(r.trace.metric,metric);
  }
  assert.deepEqual(await call('state'),before,'tracing must be read-only');
  assert.equal((await call('dijkstra_trace',{source:'MISSING',target:'D18'})).ok,false);
  assert.equal((await call('dijkstra_trace',{source:'W01',target:'D18',metric:'bad'})).ok,false);
  await page.goto('http://127.0.0.1:8765/');
  await page.waitForFunction(()=>window.fleetUI);
  await page.locator('#nav-structures').click();
  await page.locator('#ds-dijkstra-tab').click();
  await page.locator('#dj-source option[value=W01]').waitFor({state:'attached'});
  await start();
  assert.equal(await page.locator('#dj-queue li').count(),1);
  assert((await page.locator('[data-dj-row=W01]').innerText()).includes('0'));
  assert((await page.locator('[data-dj-row=D18]').innerText()).includes('∞'));
  for(let i=0;i<4;i++)await page.locator('#dj-next').click();
  assert.equal(await page.locator('#dj-table .dj-changed').count(),1);
  for(let i=0;i<40;i++){
   if(await page.locator('#dj-table .dj-changed').count()&&await page.locator('#dj-queue li').count()>=3)break;
   await page.locator('#dj-next').click();
  }
  await page.screenshot({path:path.join(__dirname,'../docs/maps/dijkstra-demo.png'),fullPage:true});
  await call('traffic',{road_id:'E010'});
  await call('advance',{minutes:1});
  const during=await call('state');
  assert(await complete()<5000);
  assert((await page.locator('#dj-result').innerText()).includes(expected.trace.result.nodes.join(' → ')));
  assert((await page.locator('#dj-result').innerText()).includes(expected.trace.result.time.toLocaleString('zh-CN',{maximumFractionDigits:6})));
  assert.deepEqual(await call('state'),during,'replay must not advance the fleet');
  await page.locator('#dj-metric').selectOption('time');
  const refreshed=await call('dijkstra_trace',{source:'W01',target:'D18',metric:'time'});
  assert(refreshed.trace.edges.find(e=>e.id==='E010').time>expected.trace.edges.find(e=>e.id==='E010').time);
  await start();await complete();
  assert((await page.locator('#dj-result').innerText()).includes(refreshed.trace.result.nodes.join(' → ')));
  assert((await page.locator('#dj-result').innerText()).includes(refreshed.trace.result.time.toLocaleString('zh-CN',{maximumFractionDigits:6})));
  await page.locator('#dj-target').selectOption('W01');
  assert(await page.locator('#dj-next').isDisabled());assert.equal(await page.locator('#dj-table tr').count(),0);
  await start();assert.equal(await complete(),3);
  assert((await page.locator('#dj-result').innerText()).includes('总距离 0 km'));
  await page.locator('#dj-metric').selectOption('time');await start();await complete();
  assert((await page.locator('#dj-progress').innerText()).includes('分钟'));
  // A disconnected draft forces duplicate candidates, a stale pop and a closed road.
  const network={schema_version:1,nodes:['S','A','B','Z'].map((id,i)=>({id,type:'transfer_station',x:i%2,y:Math.floor(i/2),demand:0,time_window:null})),edges:[
   ['SA','S','A',10,1,5],['SB','S','B',1,2,2],['BA','B','A',1,2,1],['AB','A','B',0,0,0],['SZ','S','Z',1,1,1]
  ].map(([id,from_id,to_id,distance,time,cost])=>({id,from_id,to_id,distance,time,cost,traffic_status:id==='SZ'?'closed':'clear'}))};
  const draftTrace=await call('dijkstra_trace',{source:'S',target:'Z',network});
  assert(draftTrace.ok);assert.equal(draftTrace.trace.result.reachable,false);
  assert(draftTrace.trace.events.some(e=>e.kind==='skip'));
  assert(!draftTrace.trace.events.some(e=>e.road==='SZ'));
  const tooLarge={...network,nodes:Array.from({length:81},(_,i)=>({...network.nodes[0],id:'N'+i})),edges:[]};
  assert.equal((await call('dijkstra_trace',{source:'N0',target:'N1',network:tooLarge})).ok,false);
  await page.locator('#nav-editor').click();
  await page.locator('#ed-map svg').waitFor();
  await page.locator('#ed-import').setInputFiles({name:'trace.json',mimeType:'application/json',buffer:Buffer.from(JSON.stringify(network))});
  await page.waitForFunction(()=>document.querySelectorAll('#ed-map [data-node]').length===4);
  await page.locator('#nav-structures').click();
  await page.locator('#dj-source-kind').selectOption('draft');
  await page.locator('#dj-source option[value=S]').waitFor({state:'attached'});
  await page.locator('#dj-source').selectOption('S');await page.locator('#dj-target').selectOption('Z');
  await page.locator('#dj-metric').selectOption('distance');await start();
  let stale=false,skipped=false;
  for(let i=0;i<100&&!await page.locator('#dj-next').isDisabled();i++){
   await page.locator('#dj-next').click();
   stale=stale||await page.locator('#dj-queue .dj-stale').count()>0;
   skipped=skipped||(await page.locator('#dj-message').innerText()).includes('跳过过期候选');
  }
  assert(stale&&skipped);assert((await page.locator('#dj-result').innerText()).includes('不可达'));
  assert.equal(await page.locator('#dj-map path[stroke-dasharray]').count(),1);
  assert((await page.locator('[data-dj-row=A]').innerText()).includes('2\tB'));
  for(const [metric,route] of [['distance','S → B → A'],['cost','S → B → A'],['time','S → A']]){
   await page.locator('#dj-target').selectOption('A');await page.locator('#dj-metric').selectOption(metric);await start();await complete();
   assert((await page.locator('#dj-result').innerText()).includes(route));
  }
  await page.locator('#nav-editor').click();
  network.nodes.push({id:'NEW',type:'delivery_point',x:2,y:2,demand:0,time_window:null});
  await page.locator('#ed-import').setInputFiles({name:'trace-new.json',mimeType:'application/json',buffer:Buffer.from(JSON.stringify(network))});
  await page.waitForFunction(()=>document.querySelectorAll('#ed-map [data-node]').length===5);
  await page.locator('#nav-structures').click();
  await page.locator('#dj-target option[value=NEW]').waitFor({state:'attached'});
  assert((await page.locator('#dj-result').innerText()).includes('S → A'),'same endpoints preserve old snapshot');
  await page.locator('#dj-target').selectOption('NEW');await start();await complete();
  assert((await page.locator('#dj-result').innerText()).includes('不可达'));
  for(const width of [1440,1024,390,320]){
   await page.setViewportSize({width,height:1100});
   assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'overflow '+width);
  }
  assert.deepEqual(errors,[]);
  console.log('PASS: C++ trace read-only, 3 metrics, real step replay and highlights, frozen traffic snapshot, same node, disconnected draft, stale heap entries, closed/zero edges, size limits, responsive layout');
 }finally{
  await call('configure',{settings});await browser.close();
 }
})().catch(e=>{console.error(e);process.exit(1)});
