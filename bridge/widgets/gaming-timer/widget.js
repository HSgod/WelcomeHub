// gaming-timer - session countdown timer that sends a native PS5 notification
// via WHBridge /__notify when time is up.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var NOTIFY_URL = 'http://127.0.0.1:8098/__notify?text=';
  var PRESETS = [30, 45, 60, 90];

  var styles = wh.StyleSheet.create({
    card: { borderRadius: 16, overflow: 'hidden' },
    body: { flex: 1, padding: 16 },
    row: { flexDirection: 'row', alignItems: 'center', marginTop: 8 },
    presets: { flexDirection: 'row', alignItems: 'center', marginTop: 12 },
    time: { fontSize: F.SizeLarge, flex: 1 },
    done: { color: '#6ee7a8' },
    chip: {
      height: 36, paddingHorizontal: 14, marginLeft: 8, borderRadius: 18,
      justifyContent: 'center', backgroundColor: '#ffffff1f'
    },
    chipFirst: { marginLeft: 0 },
    chipOn: { backgroundColor: '#ffffff' },
    chipText: { fontSize: F.Size3XSmall },
    chipTextOn: { color: '#17191e' },
    cap: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 'auto' }
  });

  function pad(n) { return (n < 10 ? '0' : '') + n; }

  function formatRemaining(sec) {
    sec = Math.max(0, Math.floor(sec));
    var h = Math.floor(sec / 3600);
    var m = Math.floor((sec % 3600) / 60);
    var s = sec % 60;
    return (h > 0 ? h + ':' + pad(m) : pad(m)) + ':' + pad(s);
  }

  function sendNotify(msg) {
    try {
      fetch(NOTIFY_URL + encodeURIComponent(msg)).catch(function () {});
    } catch (e) {}
  }

  function Chip(props) {
    return ce(wh.Focusable, {
      onPress: props.onPress,
      style: [styles.chip, props.first ? styles.chipFirst : null],
      focusedStyle: styles.chipOn
    }, function (selected) {
      return ce(Label, { style: [styles.chipText, selected ? styles.chipTextOn : null] }, props.label);
    });
  }

  function GamingTimer(props) {
    var settings = props.settings || {};
    var defMin = parseInt(settings.defaultMinutes, 10) || 60;

    var remState = React.useState(defMin * 60), rem = remState[0], setRem = remState[1];
    var runState = React.useState(false), running = runState[0], setRunning = runState[1];
    var finState = React.useState(false), finished = finState[0], setFinished = finState[1];
    var durRef = React.useRef(defMin * 60);

    React.useEffect(function () {
      if (!running) {
        durRef.current = defMin * 60;
        setRem(defMin * 60);
        setFinished(false);
      }
    }, [defMin]);

    React.useEffect(function () {
      if (!running) return;
      var id = setInterval(function () {
        setRem(function (prev) {
          if (prev <= 1) {
            setRunning(false);
            setFinished(true);
            sendNotify('Gaming Timer: Time is up! Take a break.');
            return 0;
          }
          return prev - 1;
        });
      }, 1000);
      return function () { clearInterval(id); };
    }, [running]);

    function resetTo(minutes) {
      var secs = minutes * 60;
      durRef.current = secs;
      setRunning(false);
      setFinished(false);
      setRem(secs);
    }

    wh.onPressed(B.Square, function () {
      setRunning(false);
      setFinished(false);
      setRem(durRef.current);
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var badge = props.active ? 'Circle: done' : (running ? 'Running' : (props.focused ? 'X: control' : null));

    return ce(View, { style: [styles.card, { width: W, height: H }] },
      ce(View, { style: styles.body },
        ce(wh.Title, { iconId: cfg.iconId || 'date_time', badge: badge }, cfg.title || 'Gaming Timer'),
        ce(View, { style: styles.row },
          ce(Label, { style: [styles.time, finished ? styles.done : null] },
            finished ? 'Time is up!' : formatRemaining(rem)),
          ce(Chip, {
            label: running ? 'Pause' : (finished ? 'Restart' : 'Start'),
            onPress: function () {
              if (finished) { setRem(durRef.current); setFinished(false); setRunning(true); }
              else { setRunning(function (v) { return !v; }); }
            }
          }),
          ce(Chip, {
            label: 'Reset',
            onPress: function () { setRunning(false); setFinished(false); setRem(durRef.current); }
          })
        ),
        H >= 240
          ? ce(View, { style: styles.presets },
              PRESETS.map(function (m, idx) {
                return ce(Chip, {
                  key: String(m),
                  first: idx === 0,
                  label: m + 'm',
                  onPress: function () { resetTo(m); }
                });
              })
            )
          : null,
        H >= 280
          ? ce(Label, { style: styles.cap }, 'X: select  |  Square: reset  |  Options: default length')
          : null
      )
    );
  }

  wh.register(GamingTimer);
})(globalThis.__wh);
