"""Formal fleet bridge checks against the actual C++ core."""
import json
import subprocess
import unittest
from ui.server import PROJECT, bridge_binary

class BridgeTests(unittest.TestCase):
    def setUp(self):
        self.process = subprocess.Popen([str(bridge_binary()),str(PROJECT/'config/network.json'),str(PROJECT/'config/orders.json')],
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8')
    def tearDown(self):
        self.process.stdin.close(); self.process.wait(timeout=5)
        self.process.stdout.close(); self.process.stderr.close()
    def call(self, **body):
        self.process.stdin.write(json.dumps(body)+'\n'); self.process.stdin.flush()
        line=self.process.stdout.readline()
        if not line: raise RuntimeError(self.process.stderr.read())
        return json.loads(line)
    def test_wire_escaping_and_recovery(self):
        before = self.call(cmd="state")
        for line in ['{"cmd":"reset","cmd":"advance"}', '{"cmd":"advance","minutes":1e999}',
                     '{"cmd":"state","x":"\\ud800"}', '{"cmd":"state"} garbage']:
            self.process.stdin.write(line + "\n")
            self.process.stdin.flush()
            self.assertFalse(json.loads(self.process.stdout.readline())["ok"])
        self.assertEqual(self.call(cmd="state"), before)
        ident = '订单🚚"\\\n\t\x00'
        result = self.order(id=ident, quantity=1.23456789012345)
        self.assertTrue(result["insertion"]["accepted"])
        record = next(o for o in self.call(cmd="state")["orders"] if o["id"] == ident)
        self.assertEqual(record["quantity"], 1.23456789012345)

    def test_one_way_map_validation(self):
        net = self.call(cmd="network")["network"]
        before = self.call(cmd="state")
        net["nodes"].append(dict(id="X", type="transfer_station", x=0, y=0))
        outbound = dict(from_id="W01", to_id="X", distance=1, time=2, cost=1)
        inbound = dict(outbound, from_id="X", to_id="W01")
        for extra in [[outbound], [inbound], [outbound, dict(inbound, traffic_status="closed")]]:
            draft = dict(net, edges=net["edges"] + extra)
            self.assertFalse(self.call(cmd="network_apply", network=draft)["ok"])
        net["edges"].extend([outbound, inbound])
        self.assertEqual(self.call(cmd="network_check", network=net)["network"], net)
        self.assertEqual(self.call(cmd="state"), before)

    def test_customer_projection_isolated_from_dispatch(self):
        self.order(id="DISPATCH-REJECT", quantity=2000)
        args = dict(pickup_node_id="T02", destination="D18", quantity=5, deadline_after=60)
        accepted = self.call(cmd="client_insert", order=args)["insertion"]
        rejected = self.call(cmd="client_insert", order=dict(args, quantity=2000))["insertion"]
        self.assertTrue(accepted["accepted"])
        self.assertFalse(rejected["accepted"])
        view = self.call(cmd="client_state")
        self.assertEqual([o["id"] for o in view["orders"]], [accepted["id"], rejected["id"]])
        self.assertEqual([v["id"] for v in view["vehicles"]], [accepted["vehicle_id"]])
        self.assertNotIn("tasks", view["vehicles"][0])
        self.assertEqual(view["orders"][0]["submitted_at"], view["time"])
        self.call(cmd="client_cancel", id=accepted["id"])
        self.assertEqual(self.call(cmd="client_state")["vehicles"], [])

    def test_bounded_stable_events(self):
        initial = self.call(cmd="state")
        first = self.order(id="FIRST", quantity=2000)
        second = self.order(id="SECOND", quantity=2000)
        self.assertEqual(second["events"][:-1], first["events"])
        self.assertEqual(second["events"][-1]["order_id"], "SECOND")
        self.assertEqual(second["events"][0]["time"], initial["time"])
        for _ in range(14):
            state = self.call(cmd="advance", minutes=10)
        times = [e["time"] for e in state["events"]]
        self.assertEqual(len(times), 240)
        self.assertEqual(times, sorted(times, reverse=True))
        self.assertEqual(times[0], state["time"])
        self.assertGreater(times[-1], initial["time"])
        self.assertEqual(len({e["time"] for e in state["events"] if e["kind"] == "traffic"}),
                         sum(e["kind"] == "traffic" for e in state["events"]))

    def test_dijkstra_trace_snapshot_and_validation(self):
        before=self.call(cmd='state')
        for metric in ['distance','time','cost']:
            trace=self.call(cmd='dijkstra_trace',source='W01',target='D18',metric=metric)['trace']
            self.assertTrue(trace['result']['reachable'])
            self.assertEqual(trace['events'][0]['kind'],'initialize')
            self.assertEqual(trace['events'][-1]['kind'],'finish')
            edges={e['id']:e for e in trace['edges']}
            for field,total in [('distance','distance'),('time','time'),('cost','cost')]:
                self.assertAlmostEqual(sum(edges[r][field] for r in trace['result']['roads']),trace['result'][total])
            self.assertEqual(self.call(cmd='state'),before)
        old=self.call(cmd='dijkstra_trace',source='W01',target='D18')['trace']
        self.call(cmd='traffic',road_id='E010')
        new=self.call(cmd='dijkstra_trace',source='W01',target='D18')['trace']
        a=next(e for e in old['edges'] if e['id']=='E010')
        b=next(e for e in new['edges'] if e['id']=='E010')
        self.assertAlmostEqual(b['time'],a['time']*1.8)
        before=self.call(cmd='state')
        for extra in [dict(source='absent',target='D18'),dict(source='W01',target='absent'),dict(source='W01',target='D18',metric='bad')]:
            self.assertFalse(self.call(cmd='dijkstra_trace',**extra)['ok'])
            self.assertEqual(self.call(cmd='state'),before)

    def test_settings_transaction_and_reset(self):
        before = self.call(cmd='state')
        for cfg in [dict(capacity_v01=1,capacity_v02=1),dict(start_time=1439),dict(seed=-1),dict(seed=1.5),dict(strategy='invalid'),dict(traffic_interval_seconds=0),dict(traffic_fraction_percent=0)]:
            with self.subTest(cfg=cfg):
                self.assertFalse(self.call(cmd='configure',settings=cfg)['ok'])
                self.assertEqual(self.call(cmd='state'),before)
        current = self.call(cmd='configure',settings=dict(capacity_v01=60,capacity_v02=50,start_time=490,
            traffic_interval_seconds=60,traffic_fraction_percent=25,seed=7,traffic_enabled=False,strategy='cost'))
        self.assertTrue(current['ok'])
        self.assertEqual(current['time'],490)
        self.assertEqual([v['capacity'] for v in current['vehicles']],[60,50])
        self.assertEqual(current['settings']['strategy'],'cost')
        advanced=self.call(cmd='advance',minutes=1)
        self.assertEqual(advanced['traffic_version'],0)
        reset=self.call(cmd='reset')
        self.assertEqual(reset['settings'],current['settings'])
        self.assertEqual(reset['time'],490)
    def test_map_draft_validation_and_atomic_apply(self):
        import copy
        net=self.call(cmd='network')['network']
        self.order(id='OLD-MANUAL')
        self.call(cmd='advance',minutes=1)
        before=self.call(cmd='state')
        invalid=[]
        disconnected=copy.deepcopy(net)
        disconnected['nodes'].append(dict(id='NEW',type='delivery_point',x=3,y=3,demand=0,time_window=None))
        invalid.append(disconnected)
        missing=copy.deepcopy(net)
        missing['nodes']=[n for n in missing['nodes'] if n['id']!='D03']
        missing['edges']=[e for e in missing['edges'] if 'D03' not in (e['from_id'],e['to_id'])]
        invalid.append(missing)
        duplicate=copy.deepcopy(net);duplicate['edges'].append(duplicate['edges'][0]);invalid.append(duplicate)
        negative=copy.deepcopy(net);negative['edges'][0]['time']=-1;invalid.append(negative)
        for draft in invalid:
            for cmd in ['network_check','network_apply']:
                self.assertFalse(self.call(cmd=cmd,network=draft)['ok'])
                self.assertEqual(self.call(cmd='state'),before)
        draft=disconnected
        for eid,a,b in [('NEWOUT','W01','NEW'),('NEWBACK','NEW','W01')]:
            draft['edges'].append(dict(id=eid,from_id=a,to_id=b,distance=1,time=1,cost=1,traffic_status='clear'))
        self.assertTrue(self.call(cmd='network_check',network=draft)['network_valid'])
        self.assertEqual(self.call(cmd='state'),before)
        applied=self.call(cmd='network_apply',network=draft)
        self.assertEqual(applied['time'],480)
        self.assertNotIn('OLD-MANUAL',[o['id'] for o in applied['orders']])
        self.assertIn('NEW',[n['id'] for n in applied['nodes']])
        self.assertTrue(self.order(id='TO-NEW',destination='NEW')['insertion']['accepted'])
        self.assertIn('NEW',[n['id'] for n in self.call(cmd='reset')['nodes']])
    def test_inspection_matches_core_graph_and_is_read_only(self):
        before=self.call(cmd='state')
        net=self.call(cmd='network')['network']
        for metric in ['distance','time','cost']:
            view=self.call(cmd='inspect',metric=metric)['inspection']
            ids=view['node_ids']
            self.assertEqual(ids,sorted(ids))
            rows={r['from_id']:r['edges'] for r in view['adjacency']}
            for i,a in enumerate(ids):
                by_to={e['to_id']:e for e in rows[a]}
                for j,b in enumerate(ids):
                    expected=0 if a==b else by_to[b][metric] if b in by_to else None
                    self.assertEqual(view['matrix'][i][j],expected)
            self.assertEqual(self.call(cmd='state'),before)
        draft=dict(schema_version=1,nodes=[
            dict(id='A',type='delivery_point',x=0,y=0),
            dict(id='B',type='delivery_point',x=1,y=1),
            dict(id='C',type='delivery_point',x=2,y=1)],edges=[
            dict(id='ZERO',from_id='A',to_id='B',distance=0,time=2,cost=0,traffic_status='closed')])
        view=self.call(cmd='inspect',metric='distance',network=draft)['inspection']
        self.assertEqual(view['source'],'draft')
        self.assertEqual(view['matrix'],[[0,0,None],[None,0,None],[None,None,0]])
        self.assertEqual(view['adjacency'][0]['edges'][0]['traffic_status'],'closed')
        self.assertEqual(self.call(cmd='state'),before)
        self.assertFalse(self.call(cmd='inspect',metric='invalid')['ok'])
        self.assertEqual(self.call(cmd='state'),before)
        self.assertEqual(self.call(cmd='network')['network'],net)
    def test_incidents_recovery_and_order_cancellation(self):
        state=self.call(cmd='configure',settings=dict(traffic_enabled=False))
        road=next(e for e in state['edges'] if e['id']=='E010')
        rain=self.call(cmd='incident_start',kind='rain',duration=2)
        self.assertEqual(rain['incidents'][0]['kind'],'rain')
        self.assertAlmostEqual(next(e for e in rain['edges'] if e['id']=='E010')['time'],road['time']*1.5)
        self.assertFalse(self.call(cmd='incident_start',kind='rain',duration=2)['ok'])
        accident=self.call(cmd='incident_start',kind='accident',road_id='E010',duration=1)
        self.assertAlmostEqual(next(e for e in accident['edges'] if e['id']=='E010')['time'],road['time']*4.5)
        expired=self.call(cmd='advance',minutes=1)
        self.assertFalse(expired['incidents'][1]['active'])
        ended=self.call(cmd='incident_end',id=expired['incidents'][0]['id'])
        self.assertAlmostEqual(next(e for e in ended['edges'] if e['id']=='E010')['time'],road['time'])
        inserted=self.order(id='CANCEL-ME',pickup_node_id='T02',destination='D18')
        self.assertTrue(inserted['insertion']['accepted'])
        before=[v['load'] for v in inserted['vehicles']]
        cancelled=self.call(cmd='cancel_order',id='CANCEL-ME')
        self.assertTrue(cancelled['cancellation']['accepted'])
        self.assertEqual([v['load'] for v in cancelled['vehicles']],before)
        self.assertEqual(sum(v['total_orders'] for v in cancelled['vehicles']),3)
        self.assertEqual(next(o for o in cancelled['orders'] if o['id']=='CANCEL-ME')['cancelled'],481)
        for v in cancelled['vehicles']:
            self.assertNotIn('CANCEL-ME',[a['order_id'] for a in v['tasks']])
        self.assertFalse(self.call(cmd='cancel_order',id='O01')['cancellation']['accepted'])
        self.assertFalse(self.call(cmd='cancel_order',id='CANCEL-ME')['cancellation']['accepted'])
        self.assertFalse(any(i['active'] for i in self.call(cmd='reset')['incidents']))
    def test_customer_orders_tracking_and_reset(self):
        self.call(cmd='configure',settings=dict(traffic_enabled=False))
        initial=self.call(cmd='client_state')
        self.assertEqual(initial['orders'],[])
        self.assertFalse(self.call(cmd='client_cancel',id='O01')['cancellation']['accepted'])
        created=self.call(cmd='client_insert',order=dict(pickup_node_id='T02',destination='D18',quantity=5,priority='urgent',deadline_after=60))
        self.assertTrue(created['insertion']['accepted'])
        oid=created['insertion']['id']
        self.assertTrue(oid.startswith('CLIENT'))
        customer=self.call(cmd='client_state')
        self.assertEqual(len(customer['orders']),1)
        o=customer['orders'][0]
        self.assertEqual(o['source'],'customer')
        self.assertEqual(o['window'],dict(earliest=480,latest=540))
        self.assertIsNotNone(o['estimated_service'])
        rain=self.call(cmd='incident_start',kind='rain',duration=10)
        after_rain=self.call(cmd='client_state')['orders'][0]
        self.assertNotEqual(after_rain['estimated_service'],o['estimated_service'])
        self.call(cmd='incident_end',id=rain['incidents'][0]['id'])
        self.assertEqual(len(customer['vehicles']),1)
        self.assertNotIn('tasks',customer['vehicles'][0])
        self.assertEqual(self.call(cmd='state')['time'],480)
        self.assertTrue(self.call(cmd='client_cancel',id=oid)['cancellation']['accepted'])
        cancelled=self.call(cmd='client_state')
        self.assertEqual(cancelled['orders'][0]['cancelled'],480)
        self.assertEqual(cancelled['vehicles'],[])
        rejected=self.call(cmd='client_insert',order=dict(pickup_node_id='W01',destination='D18',quantity=2000,priority='normal',deadline_after=60))
        self.assertFalse(rejected['insertion']['accepted'])
        self.assertEqual(len(self.call(cmd='client_state')['orders']),2)
        for deadline in [0,-1,1441]:
            self.assertFalse(self.call(cmd='client_insert',order=dict(pickup_node_id='W01',destination='D18',quantity=1,deadline_after=deadline))['ok'])
        self.call(cmd='reset')
        fresh=self.call(cmd='client_state')
        self.assertNotEqual(fresh['run_id'],initial['run_id'])
        self.assertEqual(fresh['orders'],[])
    def order(self, **kwargs):
        body=dict(id='TEST-01',warehouse='W01',destination='D05',quantity=5,priority='urgent',earliest=480,latest=720)
        if 'pickup_node_id' in kwargs: body.pop('warehouse')
        body.update(kwargs)
        return self.call(cmd='insert',order=body)
    def vehicle(self, state, vehicle_id):
        return next(v for v in state['vehicles'] if v['id']==vehicle_id)
    def finish(self):
        state=self.call(cmd='state')
        for _ in range(150):
            if state['finished']: return state
            state=self.call(cmd='advance',minutes=5); self.assertTrue(state['ok'])
            for v in state['vehicles']:
                self.assertGreaterEqual(v['load'],0); self.assertLessEqual(v['load'],v['capacity'])
        self.fail('fleet did not finish')
    def test_identity_and_shared_clock(self):
        state=self.call(cmd='state')
        self.assertEqual(state['app'],'logistics-route-planner'); self.assertEqual(state['ui_version'],2)
        self.assertFalse(state['demo']); self.assertEqual([v['id'] for v in state['vehicles']],['V01','V02'])
        self.assertEqual([v['load'] for v in state['vehicles']],[40,20])
        current=self.call(cmd='advance',minutes=1); self.assertEqual(current['time'],481)
        for old,new in zip(state['vehicles'],current['vehicles']):
            self.assertAlmostEqual(new['segment']['remaining'],old['segment']['remaining']-1)
    def test_accept_only_mutates_winner_then_completes(self):
        initial=self.call(cmd='state'); current=self.order(); decision=current['insertion']
        self.assertTrue(decision['accepted']); winner=decision['vehicle_id']; loser='V02' if winner=='V01' else 'V01'
        self.assertEqual(self.vehicle(current,loser),self.vehicle(initial,loser))
        self.assertEqual([v['load'] for v in current['vehicles']],[v['load'] for v in initial['vehicles']])
        self.assertIsNone(next(o for o in current['orders'] if o['id']=='TEST-01')['pickup'])
        done=self.finish(); order=next(o for o in done['orders'] if o['id']=='TEST-01' and o['accepted'])
        self.assertIsNotNone(order['pickup']); self.assertIsNotNone(order['completed']); self.assertEqual(order['vehicle_id'],winner)
        self.assertEqual(sum(v['delivered'] for v in done['vehicles']),4)
        for v in done['vehicles']:
            self.assertEqual(v['node_id'],'W01'); self.assertEqual(v['load'],0); self.assertEqual(v['tasks'],[]); self.assertIsNone(v['current_task'])
    def test_station_pickup_waiting_list(self):
        current=self.order(id='HUB-UI',pickup_node_id='T02',destination='D18',latest=900)
        self.assertTrue(current['insertion']['accepted'])
        self.assertEqual(next(p for p in current['pickup_points'] if p['node_id']=='T02')['waiting_orders'],['HUB-UI'])
        self.assertIn(dict(kind='pickup',order_id='HUB-UI',node_id='T02'),self.vehicle(current,current['insertion']['vehicle_id'])['tasks'])
        done=self.finish(); self.assertEqual(next(p for p in done['pickup_points'] if p['node_id']=='T02')['waiting_orders'],[])
        self.assertFalse(self.order(id='BAD',pickup_node_id='D12')['insertion']['accepted'])
    def test_rejections_preserve_both_vehicles(self):
        initial=self.call(cmd='state')
        for name,args in [('overload',dict(quantity=2000)),('window',dict(latest=480.01,destination='D25'))]:
            with self.subTest(name=name):
                result=self.order(id=name,**args); self.assertFalse(result['insertion']['accepted'])
                self.assertEqual(result['vehicles'],initial['vehicles']); self.assertEqual(result['pickup_points'],initial['pickup_points'])
                self.assertIn('V01',result['insertion']['reason']); self.assertIn('V02',result['insertion']['reason'])
    def test_shared_traffic_locks_current_segments(self):
        before=self.call(cmd='state'); road=before['vehicles'][0]['edge_id']; duration=next(e for e in before['edges'] if e['id']==road)['time']
        after=self.call(cmd='traffic',road_id=road,minutes=duration*2)
        self.assertEqual(next(e for e in after['edges'] if e['id']==road)['time'],duration*2)
        for old in before['vehicles']:
            if old['edge_id']==road: self.assertEqual(self.vehicle(after,old['id'])['segment'],old['segment'])
        advanced=self.call(cmd='advance',minutes=1)
        self.assertAlmostEqual(advanced['vehicles'][0]['segment']['remaining'],before['vehicles'][0]['segment']['remaining']-1)
    def test_invalid_duplicate_and_generated_ids(self):
        self.assertFalse(self.order(quantity=-1)['ok']); self.assertTrue(self.call(cmd='state')['ok'])
        self.assertTrue(self.order(id='MANUAL1')['insertion']['accepted']); self.assertFalse(self.order(id='MANUAL1')['insertion']['accepted'])
        generated=self.order(id=''); self.assertTrue(generated['insertion']['accepted']); self.assertEqual(generated['insertion']['id'],'MANUAL2')
        self.assertFalse(self.call(cmd='advance',minutes=1000)['ok']); self.assertFalse(self.call(cmd='traffic',road_id='missing')['ok'])
        self.assertFalse(self.order(pickup_node_id='T02',warehouse='W01')['ok'])
    def test_pending_task_sequences_survive_repair(self):
        self.assertTrue(self.order(id='SAME-A')['insertion']['accepted']); before=self.order(id='SAME-B')
        self.assertTrue(before['insertion']['accepted'])
        owners={o['id']:o['vehicle_id'] for o in before['orders'] if o['accepted']}
        for order_id in ['SAME-A','SAME-B']:
            actions=[(t['kind'],t['order_id']) for t in self.vehicle(before,owners[order_id])['tasks']]
            self.assertLess(actions.index(('pickup',order_id)),actions.index(('delivery',order_id)))
        current=self.call(cmd='traffic',road_id=before['vehicles'][0]['edge_id'])
        for a,b in zip(before['vehicles'],current['vehicles']): self.assertEqual(a['tasks'],b['tasks'])
        for _ in range(150):
            current=self.call(cmd='advance',minutes=1)
            if next(o for o in current['orders'] if o['id']=='SAME-A')['pickup'] is not None: break
        self.assertFalse(any(t['kind']=='pickup' and t['order_id']=='SAME-A' for t in self.vehicle(current,owners['SAME-A'])['tasks']))
    def test_locked_unloading_task_is_retained(self):
        current=self.call(cmd='state'); active=None
        for _ in range(600):
            active=next((v for v in current['vehicles'] if v['status']=='unloading'),None)
            if active: break
            current=self.call(cmd='advance',minutes=.5)
        self.assertIsNotNone(active)
        inserted=self.order(id='WHILE-UNLOADING',latest=900,quantity=1); self.assertTrue(inserted['insertion']['accepted'])
        self.assertEqual(self.vehicle(inserted,active['id'])['current_task'],active['current_task'])
        for _ in range(8): current=self.call(cmd='advance',minutes=.5)
        self.assertFalse(any(t['order_id']==active['current_task']['order_id'] for t in self.vehicle(current,active['id'])['tasks']))

if __name__=='__main__': unittest.main(verbosity=2)
