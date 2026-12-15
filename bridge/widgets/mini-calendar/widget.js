// mini-calendar v1.1.0 - Clean offline monthly calendar with today highlighted,
// L1/R1 month browsing, Square to jump back to today, and compact DEFAULT mode.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var MONTHS = [
    'January', 'February', 'March', 'April', 'May', 'June',
    'July', 'August', 'September', 'October', 'November', 'December'
  ];
  var WEEKDAYS = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
  var DAYS_MON = ['Mo', 'Tu', 'We', 'Th', 'Fr', 'Sa', 'Su'];
  var DAYS_SUN = ['Su', 'Mo', 'Tu', 'We', 'Th', 'Fr', 'Sa'];

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    headRow: { flexDirection: 'row', marginTop: 6, marginBottom: 4 },
    weekRow: { flexDirection: 'row', flex: 1, alignItems: 'center' },
    cell: { flex: 1, alignItems: 'center', justifyContent: 'center' },
    dow: { fontSize: F.Size4XSmall, opacity: 0.55 },
    dayWrap: { width: 32, height: 32, borderRadius: 16, alignItems: 'center', justifyContent: 'center' },
    todayWrap: { backgroundColor: '#ffffff' },
    day: { fontSize: F.Size3XSmall },
    weekend: { opacity: 0.65 },
    todayText: { color: '#17191e', opacity: 1 },
    compactRow: { flexDirection: 'row', alignItems: 'center', marginTop: 8 },
    bigDay: { fontSize: F.SizeLarge, marginRight: 14 },
    compactInfo: { flex: 1 },
    monthSub: { fontSize: F.Size2XSmall },
    dowSub: { fontSize: F.Size4XSmall, opacity: 0.6, marginTop: 2 }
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
    var hubVisible = props.hubVisible !== false;
    var ts = React.useState(Date.now()), now = ts[0], setNow = ts[1];
    var os = React.useState(0), monthOffset = os[0], setMonthOffset = os[1];

    React.useEffect(function () {
      if (!hubVisible) return;
      setNow(Date.now());
      var id = setInterval(function () { setNow(Date.now()); }, 60000);
      return function () { clearInterval(id); };
    }, [hubVisible]);

    wh.onPressed(B.L1, function () {
      setMonthOffset(function (v) { return v - 1; });
      wh.playSound('move');
    });
    wh.onPressed(B.R1, function () {
      setMonthOffset(function (v) { return v + 1; });
      wh.playSound('move');
    });
    wh.onPressed(B.Square, function () {
      if (monthOffset === 0) return;
      setMonthOffset(0);
      wh.playSound('enter');
    });

    var cur = new Date(now);
    var curYear = cur.getFullYear(), curMonth = cur.getMonth(), today = cur.getDate();
    var viewDate = new Date(curYear, curMonth + monthOffset, 1);
    var year = viewDate.getFullYear();
    var month = viewDate.getMonth();
    var isCurrentMonth = (year === curYear && month === curMonth);

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 328;
    var compact = H < 250;

    if (compact) {
      return ce(View, { style: [styles.body, { width: W, height: H }] },
        ce(wh.Title, { iconId: cfg.iconId, badge: String(curYear) }, cfg.title || 'Calendar'),
        ce(View, { style: styles.compactRow },
          ce(Label, { style: styles.bigDay }, String(today)),
          ce(View, { style: styles.compactInfo },
            ce(Label, { style: styles.monthSub, numberOfLines: 1 }, MONTHS[curMonth]),
            ce(Label, { style: styles.dowSub, numberOfLines: 1 }, WEEKDAYS[cur.getDay()])))
      );
    }

    var headers = startMon ? DAYS_MON : DAYS_SUN;
    var weeks = buildWeeks(year, month, startMon);
    var gridWrapStyle = props.focused ? { flex: 1, paddingBottom: 32 } : { flex: 1 };

    return ce(View, { style: [styles.body, { width: W, height: H }] },
      ce(wh.Title, {
        iconId: cfg.iconId,
        badge: MONTHS[month] + ' ' + year
      }, cfg.title || 'Calendar'),
      ce(View, { style: styles.headRow },
        headers.map(function (h) {
          return ce(View, { key: h, style: styles.cell },
            ce(Label, { style: styles.dow }, h));
        })),
      ce(View, { style: gridWrapStyle },
        weeks.map(function (wk, wi) {
          return ce(View, { key: 'w' + wi, style: styles.weekRow },
            wk.map(function (day, di) {
              var isToday = isCurrentMonth && day === today;
              var isWknd = startMon ? (di >= 5) : (di === 0 || di === 6);
              return ce(View, { key: 'd' + wi + '_' + di, style: styles.cell },
                day > 0
                  ? ce(View, { style: [styles.dayWrap, isToday ? styles.todayWrap : null] },
                      ce(Label, {
                        style: [styles.day, isWknd ? styles.weekend : null, isToday ? styles.todayText : null]
                      }, String(day)))
                  : null);
            }));
        }))
    );
  }

  wh.register(MiniCalendar, {
    keyGuide: function (st) {
      return { l1: 'Prev month', r1: 'Next month', square: 'Today', options: st.settings ? 'Settings' : null };
    }
  });
})(globalThis.__wh);
