// recent-captures v1.0.0 - Local PS5 screenshot photo frame powered by
// /__captures and /__capture/<idx>. Full-bleed cover image with dark scrim,
// game title from sibling .dat/appmeta, and L1/R1 or auto slideshow.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var Image = wh.Image;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var CAPTURES_URL = 'http://127.0.0.1:8098/__captures';

  var styles = wh.StyleSheet.create({
    root: { borderRadius: 16, overflow: 'hidden' },
    photo: { position: 'absolute', left: 0, top: 0 },
    topShade: {
      position: 'absolute', left: 0, right: 0, top: 0, height: 64,
      backgroundColor: '#00000055'
    },
    botShade: {
      position: 'absolute', left: 0, right: 0, bottom: 0,
      paddingHorizontal: 16, paddingVertical: 12,
      backgroundColor: '#0000008c'
    },
    botShadeFocused: { paddingBottom: 46 },
    body: { flex: 1, padding: 16 },
    capGame: { fontSize: F.Size3XSmall },
    capMeta: { fontSize: F.Size4XSmall, opacity: 0.7, marginTop: 2 },
    empty: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function RecentCaptures(props) {
    var settings = props.settings || {};
    var intervalSec = settings.interval != null ? parseInt(settings.interval, 10) : 30;
    if (isNaN(intervalSec)) intervalSec = 30;
    var showCaption = settings.showCaption !== false;
    var hubVisible = props.hubVisible !== false;

    var cs = React.useState(null), caps = cs[0], setCaps = cs[1];
    var is = React.useState(0), idx = is[0], setIdx = is[1];
    var ps = React.useState(false), paused = ps[0], setPaused = ps[1];
    var st = React.useState(false), settled = st[0], setSettled = st[1];

    React.useEffect(function () {
      var t = setTimeout(function () { setSettled(true); }, 1000);
      return function () { clearTimeout(t); };
    }, []);

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      function load() {
        fetch(CAPTURES_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) {
            if (!live) return;
            if (d && d.ok && Array.isArray(d.captures)) {
              setCaps(d.captures);
              setIdx(function (cur) { return d.captures.length ? (cur % d.captures.length) : 0; });
            } else {
              setCaps([]);
            }
          })
          .catch(function () { if (live) setCaps([]); });
      }
      load();
      var id = setInterval(load, 60000);
      return function () { live = false; clearInterval(id); };
    }, [hubVisible]);

    var count = caps ? caps.length : 0;
    React.useEffect(function () {
      if (!hubVisible || paused || intervalSec <= 0 || count < 2) return;
      var id = setInterval(function () {
        setIdx(function (cur) { return (cur + 1) % count; });
      }, intervalSec * 1000);
      return function () { clearInterval(id); };
    }, [hubVisible, paused, intervalSec, count]);

    function step(dir) {
      if (count < 2) return false;
      setIdx(function (cur) { return (cur + dir + count) % count; });
      wh.playSound('move');
    }

    wh.onPressed(B.L1, function () { return step(-1); });
    wh.onPressed(B.R1, function () { return step(1); });
    wh.onPressed(B.Square, function () {
      if (count < 2) return;
      setPaused(function (v) { return !v; });
      wh.playSound('enter');
    });
    wh.onPressed(B.Cross, function () {
      wh.playSound('enter');
      wh.launch('psgm:play?id=NPXS40087');
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 328;
    var cur = count > 0 ? caps[idx % count] : null;
    var canImg = settled && !props.editing && !!Image && !!cur;
    var badge = count > 0 ? ((idx % count) + 1 + ' / ' + count + (paused ? ' (Paused)' : '')) : null;

    var layers = [];
    if (canImg) {
      layers.push(
        ce(Image, {
          key: 'img',
          source: { uri: cur.url },
          resizeMode: 'cover',
          style: [styles.photo, { width: W, height: H }]
        })
      );
      layers.push(ce(View, { key: 'ts', style: styles.topShade }));
    }

    var body = [
      ce(wh.Title, { key: 't', iconId: cfg.iconId, badge: badge }, cfg.title || 'Recent Captures')
    ];

    if (caps === null) {
      body.push(ce(Label, { key: 'ld', style: styles.empty }, 'Scanning local screenshots...'));
    } else if (!cur) {
      body.push(ce(Label, { key: 'em', style: styles.empty, numberOfLines: 2 },
        'No JPG/PNG screenshots found in Media Gallery yet.'));
    } else if (!canImg) {
      body.push(ce(Label, { key: 'ed', style: styles.empty, numberOfLines: 1 },
        cur.game + (cur.date ? '  (' + cur.date + ')' : '')));
    }

    layers.push(ce(View, { key: 'bd', style: styles.body }, body));

    if (canImg && showCaption) {
      layers.push(
        ce(View, { key: 'cap', style: [styles.botShade, props.focused ? styles.botShadeFocused : null] },
          ce(Label, { style: styles.capGame, numberOfLines: 1 }, cur.game || 'PS5 Capture'),
          cur.date
            ? ce(Label, { style: styles.capMeta, numberOfLines: 1 }, cur.date)
            : null)
      );
    }

    return ce(View, { style: [styles.root, { width: W, height: H }] }, layers);
  }

  wh.register(RecentCaptures, {
    keyGuide: function (st) {
      return { enter: 'Gallery', l1: 'Prev', r1: 'Next', square: 'Pause', options: st.settings ? 'Settings' : null };
    }
  });
})(globalThis.__wh);
