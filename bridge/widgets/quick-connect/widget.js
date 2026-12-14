// quick-connect - displays local PS5 IP and quick-reference addresses/ports
// for Payload Loader, FTP, WH Store, and BFPilot (with live HTTP status dots).
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    row: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 24 },
    rowTall: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 32 },
    left: { flexDirection: 'row', alignItems: 'center' },
    dotOn: { width: 8, height: 8, borderRadius: 4, backgroundColor: '#6ee7a8', marginRight: 8 },
    dotOff: { width: 8, height: 8, borderRadius: 4, backgroundColor: '#ffffff44', marginRight: 8 },
    svc: { fontSize: F.Size3XSmall, opacity: 0.75 },
    addr: { fontSize: F.Size3XSmall },
    dim: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function getNativeModules() {
    try {
      if (wh.NativeModules) return wh.NativeModules;
      var req = globalThis.__whRequire;
      if (typeof req !== 'function') return null;
      var rn = req(1);
      return rn && rn.NativeModules ? rn.NativeModules : null;
    } catch (e) {
      return null;
    }
  }

  function safeCall(fn) {
    if (typeof fn !== 'function') return Promise.resolve(null);
    try {
      var r = fn();
      if (r && typeof r.then === 'function') {
        return r.then(function (v) { return v; }, function () { return null; });
      }
      return Promise.resolve(r);
    } catch (e) {
      return Promise.resolve(null);
    }
  }

  function probeHttp(url) {
    return fetch(url)
      .then(function () { return true; })
      .catch(function () { return false; });
  }

  function QuickConnect(props) {
    var settings = props.settings || {};
    var ftpPort = String(settings.ftpPort || '2121').trim() || '2121';
    var payloadPort = String(settings.payloadPort || '9021').trim() || '9021';
    var bfPort = String(settings.bfpilotPort || '8080').trim() || '8080';

    var ipState = React.useState(null), ip = ipState[0], setIp = ipState[1];
    var stState = React.useState({ store: true, bf: false }), status = stState[0], setStatus = stState[1];
    var hubVisible = props.hubVisible !== false;

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;

      function refresh() {
        var nm = getNativeModules();
        var net = nm && nm.VshNMSystemNetModule;
        if (net) {
          safeCall(net.NetCtlGetInfoIpAddress).then(function (v) {
            if (live && v) setIp(String(v));
          });
        }
        Promise.all([
          probeHttp('http://127.0.0.1:8098/__stats'),
          probeHttp('http://127.0.0.1:' + bfPort + '/')
        ]).then(function (res) {
          if (live) setStatus({ store: res[0], bf: res[1] });
        });
      }

      refresh();
      var id = setInterval(refresh, 10000);
      return function () { live = false; clearInterval(id); };
    }, [hubVisible, bfPort]);

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var compact = H < 280;
    var host = ip || '127.0.0.1';

    var rows = [
      { label: 'Payload', addr: host + ':' + payloadPort, live: null },
      { label: 'FTP', addr: 'ftp://' + host + ':' + ftpPort, live: null },
      { label: 'WH Store', addr: 'http://' + host + ':8098/__store', live: status.store },
      { label: 'BFPilot', addr: 'http://' + host + ':' + bfPort, live: status.bf }
    ];

    var maxRows = compact ? 3 : rows.length;
    var visibleRows = rows.slice(0, maxRows);

    return ce(View, { style: { width: W, height: H, borderRadius: 16, overflow: 'hidden' } },
      ce(View, { style: styles.body },
        ce(wh.Title, {
          iconId: cfg.iconId || 'wifi',
          badge: ip ? ip : 'Offline'
        }, cfg.title || 'Quick Connect'),
        visibleRows.map(function (r) {
          return ce(View, { key: r.label, style: compact ? styles.row : styles.rowTall },
            ce(View, { style: styles.left },
              ce(View, { style: r.live === false ? styles.dotOff : styles.dotOn }),
              ce(Label, { style: styles.svc }, r.label)
            ),
            ce(Label, { style: styles.addr, numberOfLines: 1 }, r.addr)
          );
        })
      )
    );
  }

  wh.register(QuickConnect);
})(globalThis.__wh);
