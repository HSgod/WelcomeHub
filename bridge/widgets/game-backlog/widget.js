// game-backlog - backlog list + random "what to play tonight" picker.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var styles = wh.StyleSheet.create({
    card: { borderRadius: 16, overflow: 'hidden' },
    body: { flex: 1, padding: 16 },
    pickRow: { flexDirection: 'row', alignItems: 'center', marginTop: 8 },
    pickText: { fontSize: F.SizeSmall, color: '#6ee7a8', flex: 1, marginRight: 10 },
    chip: {
      height: 36, paddingHorizontal: 14, borderRadius: 18,
      justifyContent: 'center', backgroundColor: '#ffffff1f'
    },
    chipOn: { backgroundColor: '#ffffff' },
    chipText: { fontSize: F.Size3XSmall },
    chipTextOn: { color: '#17191e' },
    list: { marginTop: 12 },
    itemRow: { flexDirection: 'row', alignItems: 'center', height: 28 },
    bullet: { width: 6, height: 6, borderRadius: 3, backgroundColor: '#ffffff55', marginRight: 10 },
    bulletPick: { backgroundColor: '#6ee7a8' },
    itemText: { fontSize: F.Size3XSmall, flex: 1 },
    itemDim: { opacity: 0.65 },
    cap: { fontSize: F.Size3XSmall, opacity: 0.55, marginTop: 'auto' }
  });

  function parseGames(raw) {
    return String(raw || '')
      .split(',')
      .map(function (s) { return s.trim(); })
      .filter(Boolean);
  }

  function Chip(props) {
    return ce(wh.Focusable, {
      onPress: props.onPress,
      style: styles.chip,
      focusedStyle: styles.chipOn
    }, function (selected) {
      return ce(Label, { style: [styles.chipText, selected ? styles.chipTextOn : null] }, props.label);
    });
  }

  function GameBacklog(props) {
    var settings = props.settings || {};
    var list = parseGames(settings.games || "Bloodborne, Demon's Souls, Returnal, Elden Ring, Ghost of Tsushima");
    var idxState = React.useState(0), pickIdx = idxState[0], setPickIdx = idxState[1];

    function roll() {
      if (list.length <= 1) { setPickIdx(0); return; }
      var next = Math.floor(Math.random() * list.length);
      if (next === pickIdx) next = (next + 1) % list.length;
      setPickIdx(next);
    }

    wh.onPressed(B.Square, roll);

    var safeIdx = list.length ? (pickIdx % list.length) : 0;
    var current = list.length ? list[safeIdx] : 'Add games in Options';
    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var showList = H >= 260;
    var maxItems = Math.max(1, Math.floor((H - 150) / 28));

    return ce(View, { style: [styles.card, { width: W, height: H }] },
      ce(View, { style: styles.body },
        ce(wh.Title, {
          iconId: cfg.iconId || 'trophy',
          badge: props.active ? 'Circle: done' : (props.focused ? 'Square: roll' : list.length + ' games')
        }, cfg.title || 'Game Backlog'),
        ce(View, { style: styles.pickRow },
          ce(Label, { style: styles.pickText, numberOfLines: 1 }, current),
          ce(Chip, { label: 'Roll', onPress: roll })
        ),
        showList
          ? ce(View, { style: styles.list },
              list.slice(0, maxItems).map(function (g, i) {
                var active = i === safeIdx;
                return ce(View, { key: g + '_' + i, style: styles.itemRow },
                  ce(View, { style: [styles.bullet, active ? styles.bulletPick : null] }),
                  ce(Label, { style: [styles.itemText, active ? null : styles.itemDim], numberOfLines: 1 }, g)
                );
              })
            )
          : null,
        H >= 280
          ? ce(Label, { style: styles.cap }, 'Options: edit game list  |  Square: pick random')
          : null
      )
    );
  }

  wh.register(GameBacklog);
})(globalThis.__wh);
