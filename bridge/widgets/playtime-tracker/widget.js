// playtime-tracker v2.1.0 - PS5 & PS4 playtime history (sl2_log.db + local
// daemon tracker) with live current-game session duration and cover thumbnails.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var Image = wh.Image;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var BASE = 'http://127.0.0.1:8098';
  var PLAYTIME_URL = BASE + '/__playtime';
  var ICON_URL = BASE + '/__appicon/';
  var POLL_MS = 10000;

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    nowCard: {
      flexDirection: 'row', alignItems: 'center',
      backgroundColor: '#ffffff12', borderRadius: 10,
      paddingHorizontal: 10, paddingVertical: 6, marginTop: 6, marginBottom: 4
    },
    dot: { width: 8, height: 8, borderRadius: 4, backgroundColor: '#6ee7a8', marginRight: 8 },
    nowName: { fontSize: F.Size3XSmall, color: '#6ee7a8', flex: 1, marginRight: 8 },
    nowSess: { fontSize: F.Size4XSmall, color: '#6ee7a8' },
    rowCompact: { flexDirection: 'row', alignItems: 'center', height: 28 },
    rowTall: { flexDirection: 'row', alignItems: 'center', height: 42 },
    rank: { fontSize: F.Size4XSmall, opacity: 0.45, width: 22 },
    thumb: { width: 32, height: 32, borderRadius: 6, marginRight: 10, backgroundColor: '#ffffff14' },
    nameWrap: { flex: 1, marginRight: 10 },
    name: { fontSize: F.Size3XSmall },
    sub: { fontSize: F.Size4XSmall, opacity: 0.55 },
    time: { fontSize: F.Size3XSmall, opacity: 0.85 },
    timeActive: { color: '#6ee7a8', opacity: 1 },
    dim: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function formatTime(sec) {
    sec = Math.max(0, Math.floor(sec || 0));
    var h = Math.floor(sec / 3600);
    var m = Math.floor((sec % 3600) / 60);
    if (h >= 100) return h + 'h';
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm';
    return sec > 0 ? '<1m' : '0m';
  }

  function PlaytimeTracker(props) {
    var settings = props.settings || {};
    var sortBy = settings.sort === 'recent' ? 'recent' : 'time';
    var showIcons = settings.showIcons !== false;
    var hubVisible = props.hubVisible !== false;

    var ds = React.useState(null), data = ds[0], setData = ds[1];
    var es = React.useState(null), err = es[0], setErr = es[1];
    var ns = React.useState(0), nonce = ns[0], setNonce = ns[1];

    var st = React.useState(false), settled = st[0], setSettled = st[1];
    React.useEffect(function () {
      var t = setTimeout(function () { setSettled(true); }, 1200);
      return function () { clearTimeout(t); };
    }, []);

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      function load(force) {
        fetch(force ? (PLAYTIME_URL + '?refresh=1') : PLAYTIME_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) {
            if (!live) return;
            if (d && d.ok && Array.isArray(d.games)) { setData(d); setErr(null); }
            else setErr((d && d.error) || 'No playtime data');
          })
          .catch(function (e) { if (live) setErr((e && e.message) || 'Payload unreachable'); });
      }
      load(nonce > 0);
      var id = setInterval(function () { load(false); }, POLL_MS);
      return function () { live = false; clearInterval(id); };
    }, [hubVisible, nonce]);

    wh.onPressed(B.Square, function () {
      setNonce(function (v) { return v + 1; });
      wh.playSound('enter');
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 328;
    var compact = H < 250;
    var canImages = settled && hubVisible && !props.editing && !!Image && showIcons && !compact;

    var running = data && data.running ? data.running : null;
    var games = (data && Array.isArray(data.games)) ? data.games.slice() : [];
    if (sortBy === 'recent') {
      games.sort(function (a, b) {
        if (a.active !== b.active) return a.active ? -1 : 1;
        var la = String(a.last || ''), lb = String(b.last || '');
        if (lb !== la) return lb > la ? 1 : -1;
        return (b.sec || 0) - (a.sec || 0);
      });
    } else {
      games.sort(function (a, b) { return (b.sec || 0) - (a.sec || 0); });
    }

    var rowH = compact ? 28 : 42;
    var headerH = 44 + (running ? 40 : 0);
    var bottomPad = props.focused ? 44 : 12;
    var maxRows = Math.max(1, Math.floor((H - 32 - headerH - bottomPad) / rowH));
    // Manual L1/R1 paging only (interval: 0) so cover Images are never auto-unmounted mid-load.
    var pager = wh.usePages ? wh.usePages(games.length, maxRows, { interval: 0 }) : null;
    var from = pager ? pager.first : 0;
    var end = pager ? pager.end : Math.min(games.length, maxRows);
    var visible = games.slice(from, end);

    var badge = null;
    if (pager && pager.label) badge = pager.label;
    else if (data && data.totalSec > 0) badge = formatTime(data.totalSec) + ' total';

    var body = [
      ce(wh.Title, {
        key: 't',
        iconId: cfg.iconId,
        badge: badge,
        style: { marginBottom: 4 }
      }, cfg.title || 'Playtime Tracker')
    ];

    if (running) {
      body.push(
        ce(View, { key: 'now', style: styles.nowCard },
          ce(View, { style: styles.dot }),
          ce(Label, { style: styles.nowName, numberOfLines: 1 }, running.name || running.id),
          ce(Label, { style: styles.nowSess }, '+' + formatTime(running.sessionSec)))
      );
    }

    if (!data && !err) {
      body.push(ce(Label, { key: 'ld', style: styles.dim }, 'Loading playtime history...'));
    } else if (!data && err) {
      body.push(ce(Label, { key: 'er', style: styles.dim, numberOfLines: 2 }, 'Playtime unavailable: ' + err));
    } else if (!games.length) {
      body.push(ce(Label, { key: 'em', style: styles.dim, numberOfLines: 2 },
        'No game sessions recorded yet. Launch a game to start tracking.'));
    } else {
      for (var i = 0; i < visible.length; i++) {
        var g = visible[i];
        var rankNum = from + i + 1;
        var sessText = g.sessions ? (g.sessions + (g.sessions === 1 ? ' session' : ' sessions')) : '';
        var subText = g.active
          ? ('Playing now  +' + formatTime(g.sessionSec))
          : (sessText + (g.last && g.last !== '0000-00-00' ? (sessText ? '  ' : '') + g.last : ''));
        body.push(
          ce(View, { key: 'row-' + i, style: compact ? styles.rowCompact : styles.rowTall },
            ce(Label, { style: styles.rank }, String(rankNum)),
            canImages && g.hasIcon
              ? ce(Image, { key: 'img', source: { uri: ICON_URL + g.id }, resizeMode: 'cover', style: styles.thumb })
              : (!compact && showIcons ? ce(View, { style: styles.thumb }) : null),
            ce(View, { style: styles.nameWrap },
              ce(Label, { style: styles.name, numberOfLines: 1 }, g.name || g.id),
              !compact && subText
                ? ce(Label, { style: [styles.sub, g.active ? styles.timeActive : null], numberOfLines: 1 }, subText)
                : null),
            ce(Label, { style: [styles.time, g.active ? styles.timeActive : null] }, formatTime(g.sec)))
        );
      }
    }

    return ce(View, { style: [styles.body, { width: W, height: H }] }, body);
  }

  wh.register(PlaytimeTracker, {
    keyGuide: function (st) {
      return { l1: 'Prev', r1: 'Next', square: 'Refresh', options: st.settings ? 'Settings' : null };
    }
  });
})(globalThis.__wh);
