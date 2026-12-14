// offline-trophies - displays local PS5/PS4 trophy totals and per-game
// completion progress from WelcomeHub.elf /__trophies (100% offline).
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;

  var TROPHIES_URL = 'http://127.0.0.1:8098/__trophies';

  var styles = wh.StyleSheet.create({
    card: { borderRadius: 16, overflow: 'hidden' },
    body: { flex: 1, padding: 16 },
    totals: { flexDirection: 'row', alignItems: 'center', marginTop: 8 },
    stat: { flex: 1, alignItems: 'center' },
    val: { fontSize: F.SizeSmall },
    lbl: { fontSize: F.Size3XSmall, opacity: 0.6 },
    plat: { color: '#e2e8f0' },
    gold: { color: '#fbbf24' },
    silver: { color: '#cbd5e1' },
    bronze: { color: '#d97706' },
    list: { marginTop: 14 },
    gameBlock: { marginTop: 10 },
    gameRow: { flexDirection: 'row', justifyContent: 'space-between', alignItems: 'center' },
    gName: { fontSize: F.Size3XSmall, flex: 1, marginRight: 10 },
    gPct: { fontSize: F.Size3XSmall, opacity: 0.75 },
    track: { height: 6, borderRadius: 3, marginTop: 5, backgroundColor: '#ffffff1f', overflow: 'hidden' },
    fill: { height: 6, borderRadius: 3, backgroundColor: '#38bdf8' },
    fillDone: { backgroundColor: '#6ee7a8' },
    dim: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function OfflineTrophies(props) {
    var settings = props.settings || {};
    var sortBy = settings.sort === 'progress' ? 'progress' : 'recent';
    var hubVisible = props.hubVisible !== false;

    var ds = React.useState(null), data = ds[0], setData = ds[1];

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      function poll() {
        fetch(TROPHIES_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) { if (live && d) setData(d); })
          .catch(function () {});
      }
      poll();
      var id = setInterval(poll, 15000);
      return function () { live = false; clearInterval(id); };
    }, [hubVisible]);

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var t = (data && data.ok && data.totals) ? data.totals : null;
    var games = (data && data.ok && Array.isArray(data.games)) ? data.games.slice() : [];

    if (sortBy === 'progress') {
      games.sort(function (a, b) { return (b.progress || 0) - (a.progress || 0); });
    }

    var maxGames = H < 250 ? 0 : Math.max(1, Math.floor((H - 148) / 42));

    return ce(View, { style: [styles.card, { width: W, height: H }] },
      ce(View, { style: styles.body },
        ce(wh.Title, {
          iconId: cfg.iconId || 'trophy',
          badge: t ? (t.total + ' total') : null
        }, cfg.title || 'Offline Trophies'),
        t
          ? ce(View, { style: styles.totals },
              ce(View, { style: styles.stat },
                ce(Label, { style: [styles.val, styles.plat] }, String(t.platinum)),
                ce(Label, { style: styles.lbl }, 'Plat')),
              ce(View, { style: styles.stat },
                ce(Label, { style: [styles.val, styles.gold] }, String(t.gold)),
                ce(Label, { style: styles.lbl }, 'Gold')),
              ce(View, { style: styles.stat },
                ce(Label, { style: [styles.val, styles.silver] }, String(t.silver)),
                ce(Label, { style: styles.lbl }, 'Silver')),
              ce(View, { style: styles.stat },
                ce(Label, { style: [styles.val, styles.bronze] }, String(t.bronze)),
                ce(Label, { style: styles.lbl }, 'Bronze'))
            )
          : ce(Label, { style: styles.dim }, 'Reading local trophy database...'),
        maxGames > 0 && games.length > 0
          ? ce(View, { style: styles.list },
              games.slice(0, maxGames).map(function (g, i) {
                var pct = Math.max(0, Math.min(100, g.progress || 0));
                return ce(View, { key: g.title + '_' + i, style: styles.gameBlock },
                  ce(View, { style: styles.gameRow },
                    ce(Label, { style: styles.gName, numberOfLines: 1 }, g.title),
                    ce(Label, { style: styles.gPct }, pct + '%')
                  ),
                  ce(View, { style: styles.track },
                    ce(View, { style: [styles.fill, pct >= 100 ? styles.fillDone : null, { width: pct + '%' }] })
                  )
                );
              })
            )
          : null
      )
    );
  }

  wh.register(OfflineTrophies);
})(globalThis.__wh);
