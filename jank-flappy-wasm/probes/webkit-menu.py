"""With WebKitWebDriver and an HTTP server running: python3 webkit-menu.py DRIVER_URL PAGE_URL"""
import json
import sys
import time
import urllib.request as http

base = sys.argv[1].rstrip('/') + '/session'


def post(path, data):
    req = http.Request(base + path, data=json.dumps(data).encode(),
                       headers={'Content-Type': 'application/json'})
    with http.urlopen(req, timeout=30) as resp:
        return json.load(resp)['value']


session = post('', {'capabilities': {'alwaysMatch': {'browserName': 'MiniBrowser'}}})
sid = '/' + session['sessionId']
try:
    post(sid + '/url', {'url': sys.argv[2]})
    for _ in range(100):
        result = post(sid + '/execute/sync', {'args': [], 'script': '''
          if (!window.Module || !Module._jank_test_state) return null;
          return [Module._jank_test_state(3), Module.UTF8ToString(Module._jank_gc_stats())];'''})
        if result and result[0] == 0 and 'gcs=0 ' not in result[1]:
            print(session['capabilities']['browserVersion'], 'menu:', result[1])
            break
        time.sleep(0.1)
    else:
        sys.exit('menu not reached')
finally:
    http.urlopen(http.Request(base + sid, method='DELETE')).close()
