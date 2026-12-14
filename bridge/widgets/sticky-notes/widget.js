// sticky-notes - quick offline notes and reminders on the PS5 Welcome Hub.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;

  var styles = wh.StyleSheet.create({
    card: { borderRadius: 16, overflow: 'hidden' },
    body: { flex: 1, padding: 16 },
    lineRow: { flexDirection: 'row', alignItems: 'center', marginTop: 6 },
    bar: { width: 3, height: 18, borderRadius: 2, backgroundColor: '#60a5fa', marginRight: 10 },
    text: { fontSize: F.Size3XSmall, flex: 1 },
    empty: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function StickyNotes(props) {
    var s = props.settings || {};
    var lines = [
      s.line1 !== undefined ? s.line1 : 'Options button: edit these notes',
      s.line2 !== undefined ? s.line2 : 'Great for cheat combos or reminders',
      s.line3 || '',
      s.line4 || ''
    ].map(function (l) { return String(l).trim(); }).filter(Boolean);

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var maxLines = H < 240 ? 2 : 4;

    return ce(View, { style: [styles.card, { width: W, height: H }] },
      ce(View, { style: styles.body },
        ce(wh.Title, { iconId: cfg.iconId || 'app_welcome' }, cfg.title || 'Sticky Notes'),
        lines.length > 0
          ? lines.slice(0, maxLines).map(function (ln, i) {
              return ce(View, { key: 'ln' + i, style: styles.lineRow },
                ce(View, { style: styles.bar }),
                ce(Label, { style: styles.text, numberOfLines: 1 }, ln)
              );
            })
          : ce(Label, { style: styles.empty }, 'Press Options to add your notes.')
      )
    );
  }

  wh.register(StickyNotes);
})(globalThis.__wh);
