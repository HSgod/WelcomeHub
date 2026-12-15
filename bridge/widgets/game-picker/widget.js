// game-picker v1.1.0 - Smart random picker over your actually installed PS5 &
// PS4 games (/__games) with cover art (/__appicon/<tid>), playtime info,
// Square to roll and Cross to launch immediately via wh.launch.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var Image = wh.Image;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var BASE = 'http://127.0.0.1:8098';
  var GAMES_URL = BASE + '/__games';
  var ICON_URL = BASE + '/__appicon/';

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    pickRow: { flexDirection: 'row', alignItems: 'center', marginTop: 6 },
    coverSm: { width: 64, height: 64, borderRadius: 12, marginRight: 14, backgroundColor: '#ffffff14' },
    coverLg: { width: 88, height: 88, borderRadius: 14, marginRight: 14, backgroundColor: '#ffffff14' },
    info: { flex: 1 },
    pickName: { fontSize: F.Size2XSmall, color: '#6ee7a8' },
    metaRow: { flexDirection: 'row', alignItems: 'center', marginTop: 4 },
    pill: {
      paddingHorizontal: 8, paddingVertical: 2, borderRadius: 6,
      backgroundColor: '#ffffff1a', marginRight: 8
    },
    pillTxt: { fontSize: F.Size4XSmall },
    dim: { fontSize: F.Size4XSmall, opacity: 0.6 },
    list: { marginTop: 14 },
    itemRow: { flexDirection: 'row', alignItems: 'center', height: 28 },
    dot: { width: 6, height: 6, borderRadius: 3, backgroundColor: '#ffffff44', marginRight: 10 },
    dotOn: { backgroundColor: '#6ee7a8' },
    itemName: { fontSize: F.Size3XSmall, flex: 1, marginRight: 8 },
    itemDim: { opacity: 0.6 },
    itemMeta: { fontSize: F.Size4XSmall, opacity: 0.55 },
    empty: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function formatTime(sec) {
    sec = Math.max(0, Math.floor(sec || 0));
    if (sec === 0) return 'Unplayed';
    var h = Math.floor(sec / 3600);
    var m = Math.floor((sec % 3600) / 60);
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm';
    return '<1m';
  }

  function applyFilter(games, mode) {
    if (!Array.isArray(games)) return [];
    if (mode === 'ps5') return games.filter(function (g) { return g.platform === 'PS5'; });
    if (mode === 'ps4') return games.filter(function (g) { return g.platform === 'PS4'; });
    if (mode === 'unplayed') return games.filter(function (g) { return (g.sec || 0) < 7200; });
    return games;
  }

  function GamePicker(props) {
    var settings = props.settings || {};
    var filter = settings.filter || 'all';
    var hubVisible = props.hubVisible !== false;

    var gs = React.useState(null), allGames = gs[0], setAllGames = gs[1];
    var es = React.useState(null), err = es[0], setErr = es[1];
    var is = React.useState(0), idx = is[0], setIdx = is[1];
    var st = React.useState(false), settled = st[0], setSettled = st[1];
    var lastSwitchRef = React.useRef(0);

    React.useEffect(function () {
      var t = setTimeout(function () { setSettled(true); }, 1200);
      return function () { clearTimeout(t); };
    }, []);

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      fetch(GAMES_URL)
        .then(function (r) { return r.json(); })
        .then(function (d) {
          if (!live) return;
          if (d && d.ok && Array.isArray(d.games)) {
            setAllGames(d.games);
            setErr(null);
            if (d.games.length > 1) {
              setIdx(function (cur) { return cur < d.games.length ? cur : Math.floor(Math.random() * d.games.length); });
            }
          } else {
            setErr((d && d.error) || 'Could not list games');
          }
        })
        .catch(function (e) { if (live) setErr((e && e.message) || 'Payload unreachable'); });
      return function () { live = false; };
    }, [hubVisible]);

    var list = applyFilter(allGames, filter);
    var safeIdx = list.length ? (idx % list.length) : 0;
    var picked = list.length ? list[safeIdx] : null;

    function canSwitch() {
      var now = Date.now();
      if (now - lastSwitchRef.current < 250) return false;
      lastSwitchRef.current = now;
      return true;
    }

    function roll() {
      if (list.length <= 1 || !canSwitch()) return;
      var next = Math.floor(Math.random() * list.length);
      if (next === safeIdx) next = (next + 1) % list.length;
      setIdx(next);
      wh.playSound('move');
    }

    wh.onPressed(B.Square, roll);
    wh.onPressed(B.Cross, function () {
      if (!picked) return;
      wh.playSound('enter');
      wh.launch('psgm:play?id=' + picked.id);
    });
    wh.onPressed(B.L1, function () {
      if (list.length <= 1) return false;
      if (!canSwitch()) return;
      setIdx((safeIdx - 1 + list.length) % list.length);
      wh.playSound('move');
    });
    wh.onPressed(B.R1, function () {
      if (list.length <= 1) return false;
      if (!canSwitch()) return;
      setIdx((safeIdx + 1) % list.length);
      wh.playSound('move');
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var tall = H >= 260;
    var showImg = settled && hubVisible && !props.editing && !!Image && picked && picked.hasIcon;
    var badge = list.length ? (list.length + (list.length === 1 ? ' game' : ' games')) : null;

    var body = [
      ce(wh.Title, { key: 't', iconId: cfg.iconId, badge: badge }, cfg.title || 'Game Picker')
    ];

    if (!allGames && !err) {
      body.push(ce(Label, { key: 'ld', style: styles.empty }, 'Scanning installed games...'));
    } else if (!allGames && err) {
      body.push(ce(Label, { key: 'er', style: styles.empty }, 'Library unavailable: ' + err));
    } else if (!picked) {
      body.push(ce(Label, { key: 'em', style: styles.empty, numberOfLines: 2 },
        'No games match this filter. Change filter in Options.'));
    } else {
      var coverStyle = tall ? styles.coverLg : styles.coverSm;
      body.push(
        ce(View, { key: 'p', style: styles.pickRow },
          showImg
            ? ce(Image, { key: 'cover', source: { uri: ICON_URL + picked.id }, resizeMode: 'cover', style: coverStyle })
            : ce(View, { style: coverStyle }),
          ce(View, { style: styles.info },
            ce(Label, { style: styles.pickName, numberOfLines: tall ? 2 : 1 }, picked.name || picked.id),
            ce(View, { style: styles.metaRow },
              ce(View, { style: styles.pill },
                ce(Label, { style: styles.pillTxt }, picked.platform || 'PS5')),
              ce(Label, { style: styles.dim, numberOfLines: 1 }, formatTime(picked.sec)))))
      );

      if (tall && list.length > 1) {
        var bottomPad = props.focused ? 44 : 12;
        var maxItems = Math.max(1, Math.floor((H - 32 - 44 - 94 - 14 - bottomPad) / 28));
        var rows = [];
        for (var i = 0; i < Math.min(maxItems, list.length); i++) {
          var itemIdx = (safeIdx + i) % list.length;
          var item = list[itemIdx];
          var isCur = i === 0;
          rows.push(
            ce(View, { key: item.id, style: styles.itemRow },
              ce(View, { style: [styles.dot, isCur ? styles.dotOn : null] }),
              ce(Label, { style: [styles.itemName, isCur ? null : styles.itemDim], numberOfLines: 1 }, item.name || item.id),
              ce(Label, { style: styles.itemMeta }, formatTime(item.sec)))
          );
        }
        body.push(ce(View, { key: 'ls', style: styles.list }, rows));
      }
    }

    return ce(View, { style: [styles.body, { width: W, height: H }] }, body);
  }

  wh.register(GamePicker, {
    keyGuide: function (st) {
      return { enter: 'Launch', square: 'Roll', options: st.settings ? 'Filter' : null };
    }
  });
})(globalThis.__wh);
