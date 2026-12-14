// playtime-tracker v1.1.0 - reads full historical PS5/PS4 playtime from
// WelcomeHub.elf /__playtime (sl2_log.db) and adds live current-session time
// from /__game.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;

  var BASE = 'http://127.0.0.1:8098';
  var PLAYTIME_URL = BASE + '/__playtime';
  var GAME_URL = BASE + '/__game';
  var POLL_MS = 15000;

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    nowRow: { flexDirection: 'row', alignItems: 'center', marginTop: 6, marginBottom: 4 },
    dot: { width: 8, height: 8, borderRadius: 4, backgroundColor: '#6ee7a8', marginRight: 8 },
    nowText: { fontSize: F.Size3XSmall, color: '#6ee7a8', flex: 1 },
    row: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 26 },
    rowTall: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 32 },
    name: { fontSize: F.Size3XSmall, flex: 1, marginRight: 12 },
    time: { fontSize: F.Size3XSmall, opacity: 0.75 },
    dim: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 },
    foot: { fontSize: F.Size3XSmall, opacity: 0.5, marginTop: 'auto' }
  });

  function formatTime(sec) {
    sec = Math.max(0, Math.floor(sec || 0));
    var h = Math.floor(sec / 3600);
    var m = Math.floor((sec % 3600) / 60);
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm';
    return '<1m';
  }

  function PlaytimeTracker(props) {
    var settings = props.settings || {};
    var sortBy = settings.sort === 'recent' ? 'recent' : 'time';
    var hubVisible = props.hubVisible !== false;

    var hs = React.useState([]), history = hs[0], setHistory = hs[1];
    var ns = React.useState(null), nowPlaying = ns[0], setNowPlaying = ns[1];
    var ss = React.useState(0), sessionSec = ss[0], setSessionSec = ss[1];
    var lastTidRef = React.useRef(null);
    var lastTickRef = React.useRef(Date.now());

    // Fetch full historical playtime from sl2_log.db via /__playtime
    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      function loadHistory() {
        fetch(PLAYTIME_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) {
            if (live && d && d.ok && Array.isArray(d.games)) setHistory(d.games);
          })
          .catch(function () {});
      }
      loadHistory();
      var hid = setInterval(loadHistory, 60000);
      return function () { live = false; clearInterval(hid); };
    }, [hubVisible]);

    // Track currently running game session live via /__game
    React.useEffect(function () {
      var live = true;
      function pollGame() {
        var now = Date.now();
        var dt = Math.round((now - lastTickRef.current) / 1000);
        if (dt < 1 || dt > 120) dt = Math.round(POLL_MS / 1000);
        lastTickRef.current = now;

        fetch(GAME_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) {
            if (!live) return;
            if (d && d.running && d.titleId) {
              var tid = String(d.titleId);
              if (lastTidRef.current !== tid) {
                lastTidRef.current = tid;
                setSessionSec(0);
              } else {
                setSessionSec(function (v) { return v + dt; });
              }
              setNowPlaying({ id: tid, name: d.name || tid });
            } else {
              lastTidRef.current = null;
              setNowPlaying(null);
              setSessionSec(0);
            }
          })
          .catch(function () {});
      }
      pollGame();
      var gid = setInterval(pollGame, POLL_MS);
      return function () { live = false; clearInterval(gid); };
    }, []);

    // Merge historical games with live running session
    var list = history.map(function (g) {
      var extra = (nowPlaying && nowPlaying.id === g.id) ? sessionSec : 0;
      return { id: g.id, name: g.name || g.id, sec: (g.sec || 0) + extra, last: g.last || '' };
    });
    if (nowPlaying && !list.some(function (g) { return g.id === nowPlaying.id; })) {
      list.unshift({ id: nowPlaying.id, name: nowPlaying.name, sec: sessionSec, last: '9999-99-99' });
    }

    list.sort(function (a, b) {
      if (sortBy === 'recent') return b.last > a.last ? 1 : (b.last < a.last ? -1 : b.sec - a.sec);
      return b.sec - a.sec;
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var compact = H < 280;
    var rowH = compact ? 26 : 32;
    var usedH = 32 + 44 + (nowPlaying ? 26 : 0) + (H >= 280 ? 24 : 0);
    var maxRows = Math.max(1, Math.floor((H - usedH) / rowH));
    var visible = list.slice(0, maxRows);

    return ce(View, { style: { width: W, height: H, borderRadius: 16, overflow: 'hidden' } },
      ce(View, { style: styles.body },
        ce(wh.Title, {
          iconId: cfg.iconId || 'trophy',
          badge: list.length ? (list.length + ' games') : null
        }, cfg.title || 'Playtime Tracker'),
        nowPlaying
          ? ce(View, { style: styles.nowRow },
              ce(View, { style: styles.dot }),
              ce(Label, { style: styles.nowText, numberOfLines: 1 },
                nowPlaying.name + ' (+' + formatTime(sessionSec) + ')'))
          : null,
        visible.length > 0
          ? visible.map(function (item) {
              return ce(View, { key: item.id, style: compact ? styles.row : styles.rowTall },
                ce(Label, { style: styles.name, numberOfLines: 1 }, item.name),
                ce(Label, { style: styles.time }, formatTime(item.sec)));
            })
          : ce(Label, { style: styles.dim }, 'Reading PS5 activity log (sl2_log.db)...'),
        !compact
          ? ce(Label, { style: styles.foot }, 'History from PS5 sl2_log.db  |  Options: sort order')
          : null
      )
    );
  }

  wh.register(PlaytimeTracker);
})(globalThis.__wh);
