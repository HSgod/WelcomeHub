// countdown - offline countdown to upcoming game releases or custom dates.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;

  var styles = wh.StyleSheet.create({
    card: { borderRadius: 16, overflow: 'hidden' },
    body: { flex: 1, padding: 16 },
    row: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 28 },
    rowTall: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', height: 36 },
    name: { fontSize: F.Size3XSmall, flex: 1, marginRight: 12 },
    days: { fontSize: F.Size3XSmall, color: '#93c5fd' },
    soon: { color: '#6ee7a8' },
    past: { opacity: 0.5 },
    empty: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function parseEvent(raw, nowMs) {
    raw = String(raw || '').trim();
    if (!raw) return null;
    var sep = raw.indexOf('|');
    if (sep < 1) return null;
    var name = raw.slice(0, sep).trim();
    var dateStr = raw.slice(sep + 1).trim();
    var m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(dateStr);
    if (!m || !name) return null;
    var target = new Date(+m[1], +m[2] - 1, +m[3], 0, 0, 0).getTime();
    var diffDays = Math.ceil((target - nowMs) / 86400000);
    return { name: name, date: dateStr, days: diffDays };
  }

  function formatDays(d) {
    if (d > 1) return d + ' days';
    if (d === 1) return 'Tomorrow';
    if (d === 0) return 'Today!';
    return Math.abs(d) + 'd ago';
  }

  function Countdown(props) {
    var settings = props.settings || {};
    var ts = React.useState(Date.now()), now = ts[0], setNow = ts[1];

    React.useEffect(function () {
      var id = setInterval(function () { setNow(Date.now()); }, 60000);
      return function () { clearInterval(id); };
    }, []);

    var list = [
      parseEvent(settings.event1 !== undefined ? settings.event1 : 'New Year 2027|2027-01-01', now),
      parseEvent(settings.event2 !== undefined ? settings.event2 : 'Summer Break|2027-06-21', now),
      parseEvent(settings.event3 || '', now)
    ].filter(Boolean);

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var compact = H < 260;
    var maxRows = compact ? 2 : 3;

    return ce(View, { style: [styles.card, { width: W, height: H }] },
      ce(View, { style: styles.body },
        ce(wh.Title, { iconId: cfg.iconId || 'date_time' }, cfg.title || 'Countdown'),
        list.length > 0
          ? list.slice(0, maxRows).map(function (ev, i) {
              var dStyle = ev.days < 0 ? styles.past : (ev.days <= 7 ? styles.soon : null);
              return ce(View, { key: ev.name + '_' + i, style: compact ? styles.row : styles.rowTall },
                ce(Label, { style: styles.name, numberOfLines: 1 }, ev.name),
                ce(Label, { style: [styles.days, dStyle] }, formatDays(ev.days))
              );
            })
          : ce(Label, { style: styles.empty }, 'Add events in Options using Name|YYYY-MM-DD format.')
      )
    );
  }

  wh.register(Countdown);
})(globalThis.__wh);
