// mini-status - compact MINI pill showing clock, APU temp, and free storage.
(function (wh) {
  var React = wh.React;
  var ce = React.createElement;
  var DEG = String.fromCharCode(176);
  var SEP = ' ' + String.fromCharCode(183) + ' ';
  var STATS_URL = 'http://127.0.0.1:8098/__stats';

  var styles = wh.StyleSheet.create({
    root: { height: 56, borderRadius: 28, padding: 8, paddingRight: 18, flexDirection: 'row', alignItems: 'center' },
    icon: { width: 40, height: 40, marginRight: 8 },
    text: { fontSize: wh.FontSizePS.Size2XSmall, maxWidth: 424 },
    warm: { color: '#ffb347' },
    hot: { color: '#ff5a4f' }
  });

  function pad(n) { return (n < 10 ? '0' : '') + n; }

  function formatTemp(c, unit) {
    if (c == null) return '--';
    return unit === 'f' ? Math.round(c * 9 / 5 + 32) + DEG + 'F' : c + DEG + 'C';
  }

  function formatFree(storage) {
    if (!Array.isArray(storage) || !storage.length) return null;
    var best = storage[0];
    for (var i = 0; i < storage.length; i++) {
      if (storage[i].name === 'internal') { best = storage[i]; break; }
    }
    if (!best || best.free == null) return null;
    var gb = best.free / 1e9;
    return (gb >= 100 ? Math.round(gb) : Math.round(gb * 10) / 10) + ' GB free';
  }

  function MiniStatus(props) {
    var settings = props.settings || {};
    var unit = settings.unit === 'f' ? 'f' : 'c';
    var hubVisible = props.hubVisible !== false;

    var ts = React.useState(Date.now()), now = ts[0], setNow = ts[1];
    var ss = React.useState(null), stats = ss[0], setStats = ss[1];

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      var cid = setInterval(function () { if (live) setNow(Date.now()); }, 10000);

      function poll() {
        fetch(STATS_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) { if (live && d) setStats(d); })
          .catch(function () {});
      }
      poll();
      var sid = setInterval(poll, 5000);
      return function () { live = false; clearInterval(cid); clearInterval(sid); };
    }, [hubVisible]);

    var d = new Date(now);
    var clock = pad(d.getHours()) + ':' + pad(d.getMinutes());
    var t = stats ? (stats.socTemp != null ? stats.socTemp : stats.cpuTemp) : null;
    var free = stats ? formatFree(stats.storage) : null;

    var parts = [clock, formatTemp(t, unit)];
    if (free) parts.push(free);

    var tStyle = t != null && t >= 90 ? styles.hot : (t != null && t >= 80 ? styles.warm : null);
    var cfg = props.config || {};

    return ce(wh.View, { style: styles.root },
      ce(wh.IconPS, { iconId: cfg.iconId || 'ps5', style: styles.icon }),
      ce(wh.Label, { numberOfLines: 1, style: [styles.text, tStyle] }, parts.join(SEP))
    );
  }

  wh.register(MiniStatus);
})(globalThis.__wh);
