"""HTTP integration checks against the formal C++ bridge; stdlib only."""
import json
from pathlib import Path
import subprocess
import sys
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen
from http.server import ThreadingHTTPServer
from ui.server import Bridge, Handler

ROOT = Path(__file__).resolve().parents[1]

class QuietHandler(Handler):
    def log_message(self, *args):
        pass

class UIHTTPTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run([sys.executable,str(ROOT / "ui/build_live.py")], check=True, capture_output=True)
        cls.bridge = Bridge()
        try:
            cls.bridge.command({"cmd":"state"})
            QuietHandler.bridge = cls.bridge
            cls.server = ThreadingHTTPServer(("127.0.0.1",0), QuietHandler)
        except Exception:
            cls.bridge.close()
            raise
        cls.url = f"http://127.0.0.1:{cls.server.server_port}"
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join(timeout=3)
        cls.bridge.close()
        cls.bridge.process.stdout.close()
        cls.bridge.process.stderr.close()

    def setUp(self):
        self.bridge.command({"cmd":"reset"})

    def post(self, body, **headers):
        request = Request(self.url+"/api/command", data=json.dumps(body).encode(),
                          headers={"Content-Type":"application/json",**headers})
        with urlopen(request, timeout=10) as response:
            return json.load(response)

    def test_duplicate_fields_do_not_change_clock(self):
        before = self.post({"cmd": "state"})
        request = Request(self.url + "/api/command", data=b'{"cmd":"advance","minutes":1,"minutes":3}',
                          headers={"Content-Type": "application/json"})
        with self.assertRaises(HTTPError) as caught:
            urlopen(request, timeout=10)
        self.assertEqual(caught.exception.code, 400)
        self.assertEqual(self.post({"cmd": "state"}), before)

    def test_trace_large_draft_and_limits(self):
        before=self.post({'cmd':'state'})
        network={'schema_version':1,'nodes':[dict(id=f'NODE_{i:03}_DEMONSTRATION',type='transfer_station',x=i,y=i,demand=0,time_window=None) for i in range(80)],'edges':[]}
        body={'cmd':'dijkstra_trace','source':network['nodes'][0]['id'],'target':network['nodes'][1]['id'],'network':network}
        self.assertGreater(len(json.dumps(body).encode()),8192)
        response=self.post(body)
        self.assertTrue(response['ok'])
        self.assertFalse(response['trace']['result']['reachable'])
        self.assertEqual(response['trace']['source_kind'],'draft')
        network['nodes'].append(dict(network['nodes'][0],id='EXCESS'))
        self.assertFalse(self.post(body)['ok'])
        network['nodes'].pop()
        for a in network['nodes']:
            for b in network['nodes']:
                if a['id']!=b['id'] and len(network['edges'])<401:
                    network['edges'].append(dict(id='E'+str(len(network['edges'])),from_id=a['id'],to_id=b['id'],distance=0,time=0,cost=0,traffic_status='clear'))
        self.assertFalse(self.post(body)['ok'])
        self.assertEqual(self.post({'cmd':'state'}),before)
        with urlopen(self.url+'/dijkstra_demo.js',timeout=5) as response:
            self.assertIn('dijkstra_trace',response.read().decode())

    def test_formal_page_and_identity(self):
        with urlopen(self.url+"/", timeout=5) as response:
            html = response.read().decode("utf-8")
        self.assertIn("正式系统 · 双车调度",html)
        self.assertIn('id="vehicles"',html)
        self.assertIn('每分钟处罚 1 分',html)
        self.assertNotIn('超时每单处罚 10 分',html)
        with urlopen(self.url+"/api/state", timeout=5) as response:
            state = json.load(response)
        self.assertEqual(state["app"],"logistics-route-planner")
        self.assertEqual(state["time"],480)
        self.assertEqual(state["penalty_rule"],{"rate_per_minute":1.0,"rounding":"ceil","based_on":"service_start"})

    def test_insert_advance_and_refresh_state(self):
        inserted = self.post({"cmd":"insert","order":{"warehouse":"W01","destination":"D05",
            "quantity":15,"earliest":480,"latest":720,"priority":"urgent"}})
        self.assertTrue(inserted["insertion"]["accepted"])
        winner = next(v for v in inserted["vehicles"] if v["id"]==inserted["insertion"]["vehicle_id"])
        self.assertEqual(winner["current_task"]["kind"],"pickup")
        self.assertEqual(len([o for o in inserted["orders"] if o["accepted"]]),4)
        advanced = self.post({"cmd":"advance","minutes":1})
        self.assertEqual(advanced["time"],481)
        with urlopen(self.url+"/api/state", timeout=5) as response:
            refreshed = json.load(response)
        self.assertEqual(refreshed["vehicles"],advanced["vehicles"])

    def test_manual_traffic_is_available(self):
        before = self.post({"cmd":"state"})
        road = before["vehicles"][0]["edge_id"]
        result = self.post({"cmd":"traffic","road_id":road})
        self.assertTrue(result["ok"])
        self.assertGreater(result["traffic_version"],before["traffic_version"])

    def test_incident_commands(self):
        result=self.post({"cmd":"incident_start","kind":"rain","duration":1})
        self.assertTrue(result["incidents"][0]["active"])
        ended=self.post({"cmd":"incident_end","id":result["incidents"][0]["id"]})
        self.assertFalse(ended["incidents"][0]["active"])
        rejected=self.post({"cmd":"cancel_order","id":"O01"})
        self.assertFalse(rejected["cancellation"]["accepted"])

    def test_customer_page_and_shared_state(self):
        with urlopen(self.url+"/customer.html",timeout=5) as response:
            self.assertIn('id="customer-form"',response.read().decode('utf-8'))
        inserted=self.post({"cmd":"client_insert","order":{"pickup_node_id":"T02","destination":"D18","quantity":5,"priority":"urgent","deadline_after":60}})
        oid=inserted["insertion"]["id"]
        self.assertTrue(inserted["insertion"]["accepted"])
        with urlopen(self.url+"/api/customer/state",timeout=5) as response:
            state=json.load(response)
        self.assertEqual([o["id"] for o in state["orders"]],[oid])
        self.assertIn(oid,[o["id"] for o in self.post({"cmd":"state"})["orders"]])
        self.assertTrue(self.post({"cmd":"client_cancel","id":oid})["cancellation"]["accepted"])

    def test_network_payload_and_failed_apply(self):
        original=self.post({"cmd":"network"})["network"]
        self.assertGreater(len(json.dumps(original)),8192)
        before=self.post({"cmd":"state"})
        self.assertTrue(self.post({"cmd":"network_check","network":original})["network_valid"])
        self.assertEqual(self.post({"cmd":"inspect","network":original})["inspection"]["source"],"draft")
        self.assertEqual(self.post({"cmd":"state"}),before)
        invalid=dict(original,nodes=[])
        self.assertFalse(self.post({"cmd":"network_apply","network":invalid})["ok"])
        self.assertEqual(self.post({"cmd":"state"}),before)
        with self.assertRaises(HTTPError) as caught:
            self.post({"cmd":"state","padding":"x"*9000})
        self.assertEqual(caught.exception.code,400)

    def test_unknown_command_and_external_origin_cannot_mutate_state(self):
        for body, headers, status in [({"cmd":"unknown"},{},400),
                ({"cmd":"reset"},{"Origin":"https://example.com"},403)]:
            with self.subTest(status=status):
                with self.assertRaises(HTTPError) as caught:
                    self.post(body,**headers)
                self.assertEqual(caught.exception.code,status)
        self.assertEqual(self.bridge.command({"cmd":"state"})["time"],480)

    def test_invalid_input_returns_error_without_stopping_service(self):
        invalid = self.post({"cmd":"insert","order":{"warehouse":"W01","destination":"D05",
            "quantity":-5,"earliest":480,"latest":720}})
        self.assertFalse(invalid["ok"])
        self.assertTrue(self.post({"cmd":"state"})["ok"])

if __name__ == "__main__":
    unittest.main(verbosity=2)
