// mini-calendar - clean offline monthly calendar with today highlighted.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;

  var MONTHS = [
    'January', 'February', 'March', 'April', 'May', 'June',
    'July', 'August', 'September', 'October', 'November', 'December'
  ];
  var DAYS_MON = ['Mo', 'Tu', 'We', 'Th', 'Fr', 'Sa', 'Su'];
  var DAYS_SUN = ['Su', 'Mo', 'Tu', 'We', 'Th', 'Fr', 'Sa'];

  var styles = wh.StyleSheet.create({
    card: { borderRadius: 16, overflow: 'hidden' },
    body: { flex: 1, padding: 16 },
    headRow: { flexDirection: 'row', marginTop: 6, marginBottom: 4 },
    weekRow: { flexDirection: 'row', flex: 1, alignItems: 'center' },
    cell: { flex: 1, alignItems: 'center', justifyContent: 'center' },
    dow: { fontSize: F.Size3XSmall, opacity: 0.55 },
    dayWrap: { width: 32, height: 32, borderRadius: 16, alignItems: 'center', justifyContent: 'center' },
    todayWrap: { backgroundColor: '#ffffff' },
    day: { fontSize: F.Size3XSmall },
    todayText: { color: '#17191e' },
    compactRow: { flexDirection: 'row', alignItems: 'baseline', marginTop: 10 },
    bigDay: { fontSize: F.SizeLarge, marginRight: 12 },
    monthSub: { fontSize: F.SizeSmall, opacity: 0.75 }
  });

  function buildWeeks(year, month, startMon) {
    var firstDow = new Date(year, month, 1).getDay();
    var pad = startMon ? (firstDow === 0 ? 6 : firstDow - 1) : firstDow;
    var daysInMonth = new Date(year, month + 1, 0).getDate();
    var cells = [];
    for (var i = 0; i < pad; i++) cells.push(0);
    for (var d = 1; d <= daysInMonth; d++) cells.push(d);
    while (cells.length % 7 !== 0) cells.push(0);
    var weeks = [];
    for (var w = 0; w < cells.length; w += 7) weeks.push(cells.slice(w, w + 7));
    return weeks;
  }

  function MiniCalendar(props) {
    var settings = props.settings || {};
    var startMon = settings.weekStart !== 'sun';
    var ts = React.useState(Date.now()), now = ts[0], setNow = ts[1];

    React.useEffect(function () {
      var id = setInterval(function () { setNow(Date.now()); }, 60000);
      return function () { clearInterval(id); };
    }, []);

    var d = new Date(now);
    var year = d.getFullYear();
    var month = d.getMonth();
    var today = d.getDate();
    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 320;
    var compact = H < 260;

    if (compact) {
      return ce(View, { style: [styles.card, { width: W, height: H }] },
        ce(View, { style: styles.body },
          ce(wh.Title, { iconId: cfg.iconId || 'date_time' }, cfg.title || 'Mini Calendar'),
          ce(View, { style: styles.compactRow },
            ce(Label, { style: styles.bigDay }, String(today)),
            ce(Label, { style: styles.monthSub }, MONTHS[month] + ' ' + year)
          )
        )
      );
    }

    var headers = startMon ? DAYS_MON : DAYS_SUN;
    var weeks = buildWeeks(year, month, startMon);

    return ce(View, { style: [styles.card, { width: W, height: H }] },
      ce(View, { style: styles.body },
        ce(wh.Title, {
          iconId: cfg.iconId || 'date_time',
          badge: MONTHS[month] + ' ' + year
        }, cfg.title || 'Calendar'),
        ce(View, { style: styles.headRow },
          headers.map(function (h) {
            return ce(View, { key: h, style: styles.cell },
              ce(Label, { style: styles.dow }, h));
          })
        ),
        weeks.map(function (wk, wi) {
          return ce(View, { key: 'w' + wi, style: styles.weekRow },
            wk.map(function (day, di) {
              var isToday = day === today;
              return ce(View, { key: 'd' + wi + '_' + di, style: styles.cell },
                day > 0
                  ? ce(View, { style: [styles.dayWrap, isToday ? styles.todayWrap : null] },
                      ce(Label, { style: [styles.day, isToday ? styles.todayText : null] }, String(day)))
                  : null
              );
            })
          );
        })
      )
    );
  }

  wh.register(MiniCalendar);
})(globalThis.__wh);
