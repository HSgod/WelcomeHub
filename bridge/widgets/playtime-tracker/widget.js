// playtime-tracker - offline local playtime tracker powered by WHBridge /__game
// and persistent storage (/__wget & /__wset).
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var BASE = 'http://127.0.0.1:8098';
  var GAME_URL = BASE + '/__game';
  var STORE_ID = 'playtime-tracker-data';
  var POLL_MS = 15000;
  var MAX_GAMES = 10;

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    nowRow: { flexDirection: 'row', alignItems: 'center', marginTop: 6, marginBottom: 4 },
    dot: { width: 8, height: 8, borderRadius: 4, backgroundColor: '#6ee7a8', marginRight: 8 },
    nowText: { fontSize: F.Size3XSmall, color: '#6ee7a8', flex: 1 },
    row: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 26 },
    rowTall: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 32 },
    name: { fontSize: F.Size3XSmall, flex: 1, marginRight: 12 },
    time: { fontSize: F.Size3XSmall, opacity: 0.7 },
    dim: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 },
    foot: { fontSize: F.Size3XSmall, opacity: 0.5, marginTop: 'auto' }
  });

  function toHex(str) {
    var out = '';
    for (var i = 0; i < str.length; i++) {
      var c = str.charCodeAt(i) & 0xff;
      out += (c < 16 ? '0' : '') + c.toString(16);
    }
    return out;
  }

  function trimName(s) {
    s = String(s || '').replace(/[^\x20-\x7e]/g, ' ').trim();
    return s.length > 28 ? s.slice(0, 27) + '~' : s;
  }

  function formatTime(sec) {
    sec = Math.max(0, Math.floor(sec || 0));
    var h = Math.floor(sec / 3600);
    var m = Math.floor((sec % 3600) / 60);
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm';
    return '<1m';
  }

  function pruneGames(map) {
    var keys = Object.keys(map || {});
    if (keys.length <= MAX_GAMES) return map;
    keys.sort(function (a, b) {
      return (map[b].sec || 0) - (map[a].sec || 0);
    });
    var next = {};
    for (var i = 0; i < MAX_GAMES; i++) next[keys[i]] = map[keys[i]];
    return next;
  }

  function saveStore(map) {
    try {
      var payload = JSON.stringify({ g: pruneGames(map) });
      if (payload.length > 1800) return;
      fetch(BASE + '/__wset?w=' + STORE_ID + '&h=' + toHex(payload)).catch(function () {});
    } catch (e) {}
  }

  function PlaytimeTracker(props) {
    var settings = props.settings || {};
    var sortBy = settings.sort === 'recent' ? 'recent' : 'time';

    var gs = React.useState({}), games = gs[0], setGames = gs[1];
    var ns = React.useState(null), nowPlaying = ns[0], setNowPlaying = ns[1];
    var ss = React.useState(0), sessionSec = ss[0], setSessionSec = ss[1];
    var gamesRef = React.useRef({});
    var lastTidRef = React.useRef(null);
    var lastTickRef = React.useRef(Date.now());
    var dirtyTicksRef = React.useRef(0);

    React.useEffect(function () {
      var live = true;
      fetch(BASE + '/__wget?w=' + STORE_ID)
        .then(function (r) { return r.json(); })
        .then(function (d) {
          if (!live || !d || !d.g) return;
          gamesRef.current = d.g;
          setGames(d.g);
        })
        .catch(function () {});

      function poll() {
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
              var nm = trimName(d.name || tid);
              if (lastTidRef.current !== tid) {
                lastTidRef.current = tid;
                setSessionSec(0);
              } else {
                setSessionSec(function (v) { return v + dt; });
              }
              setNowPlaying({ titleId: tid, name: nm });

              var cur = Object.assign({}, gamesRef.current);
              var prev = cur[tid] || { n: nm, s: 0, l: 0 };
              cur[tid] = { n: nm, s: (prev.s || 0) + dt, l: Math.floor(now / 1000) };
              gamesRef.current = cur;
              setGames(cur);

              dirtyTicksRef.current += 1;
              if (dirtyTicksRef.current >= 4) {
                dirtyTicksRef.current = 0;
                saveStore(cur);
              }
            } else {
              if (lastTidRef.current && dirtyTicksRef.current > 0) {
                dirtyTicksRef.current = 0;
                saveStore(gamesRef.current);
              }
              lastTidRef.current = null;
              setNowPlaying(null);
              setSessionSec(0);
            }
          })
          .catch(function () {});
      }

      poll();
      var id = setInterval(poll, POLL_MS);
      return function () { live = false; clearInterval(id); };
    }, []);

    wh.onPressed(B.Square, function () {
      gamesRef.current = {};
      setGames({});
      setSessionSec(0);
      saveStore({});
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var compact = H < 280;
    var rowH = compact ? 26 : 32;
    var usedH = 32 + 44 + (nowPlaying ? 26 : 0) + (H >= 280 ? 24 : 0);
    var maxRows = Math.max(1, Math.floor((H - usedH) / rowH));

    var list = Object.keys(games).map(function (k) {
      return { id: k, name: games[k].n || k, sec: games[k].s || 0, last: games[k].l || 0 };
    });
    list.sort(function (a, b) {
      return sortBy === 'recent' ? (b.last - a.last) : (b.sec - a.sec);
    });
    list = list.slice(0, maxRows);

    return ce(View, { style: { width: W, height: H, borderRadius: 16, overflow: 'hidden' } },
      ce(View, { style: styles.body },
        ce(wh.Title, {
          iconId: cfg.iconId || 'trophy',
          badge: props.focused ? 'Square: reset' : null
        }, cfg.title || 'Playtime Tracker'),
        nowPlaying
          ? ce(View, { style: styles.nowRow },
              ce(View, { style: styles.dot }),
              ce(Label, { style: styles.nowText, numberOfLines: 1 },
                nowPlaying.name + ' (' + formatTime(sessionSec) + ')'))
          : null,
        list.length > 0
          ? list.map(function (item) {
              return ce(View, { key: item.id, style: compact ? styles.row : styles.rowTall },
                ce(Label, { style: styles.name, numberOfLines: 1 }, item.name),
                ce(Label, { style: styles.time }, formatTime(item.sec)));
            })
          : ce(Label, { style: styles.dim }, 'No playtime recorded yet. Launch a game to start tracking.'),
        !compact
          ? ce(Label, { style: styles.foot }, 'Options: sort order  •  Square: clear history')
          : null
      )
    );
  }

  wh.register(PlaytimeTracker);
})(globalThis.__wh);
