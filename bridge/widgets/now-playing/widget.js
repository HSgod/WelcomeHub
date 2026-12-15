// now-playing v1.1.0 - Spotlight card for the currently running or last played
// PS5/PS4 game: cover art (icon0.png), live session duration, lifetime playtime,
// and one-click Launch/Resume (X) or Game Hub (Triangle).
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var Image = wh.Image;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var BASE = 'http://127.0.0.1:8098';
  var PLAYTIME_URL = BASE + '/__playtime';
  var GAMES_URL = BASE + '/__games';
  var ICON_URL = BASE + '/__appicon/';

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    hero: { flexDirection: 'row', alignItems: 'center', marginTop: 6 },
    coverSm: { width: 64, height: 64, borderRadius: 12, marginRight: 14, backgroundColor: '#ffffff14' },
    coverLg: { width: 108, height: 108, borderRadius: 16, marginRight: 16, backgroundColor: '#ffffff14' },
    info: { flex: 1 },
    gameTitle: { fontSize: F.Size2XSmall },
    gameTitleLg: { fontSize: F.SizeXSmall },
    metaRow: { flexDirection: 'row', alignItems: 'center', marginTop: 4 },
    dot: { width: 8, height: 8, borderRadius: 4, backgroundColor: '#6ee7a8', marginRight: 6 },
    liveTxt: { fontSize: F.Size4XSmall, color: '#6ee7a8' },
    dimTxt: { fontSize: F.Size4XSmall, opacity: 0.6 },
    pill: {
      paddingHorizontal: 8, paddingVertical: 2, borderRadius: 6,
      backgroundColor: '#ffffff1a', marginRight: 8
    },
    pillTxt: { fontSize: F.Size4XSmall },
    statsRow: { flexDirection: 'row', marginTop: 18 },
    statCell: { flex: 1 },
    statVal: { fontSize: F.SizeSmall },
    statValLive: { color: '#6ee7a8' },
    statCap: { fontSize: F.Size4XSmall, opacity: 0.55 },
    hint: { fontSize: F.Size4XSmall, opacity: 0.55, marginTop: 14 },
    empty: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function formatTime(sec) {
    sec = Math.max(0, Math.floor(sec || 0));
    var h = Math.floor(sec / 3600);
    var m = Math.floor((sec % 3600) / 60);
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm';
    return sec > 0 ? '<1m' : '0m';
  }

  function platformOf(tid) {
    return tid && tid.charAt(0) === 'P' ? 'PS5' : 'PS4';
  }

  function NowPlaying(props) {
    var hubVisible = props.hubVisible !== false;
    var ds = React.useState(null), pt = ds[0], setPt = ds[1];
    var fs = React.useState(null), fallbackGame = fs[0], setFallbackGame = fs[1];
    var st = React.useState(false), settled = st[0], setSettled = st[1];

    React.useEffect(function () {
      var t = setTimeout(function () { setSettled(true); }, 1200);
      return function () { clearTimeout(t); };
    }, []);

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      function load() {
        fetch(PLAYTIME_URL)
          .then(function (r) { return r.json(); })
          .then(function (d) {
            if (!live) return;
            if (d && d.ok) {
              setPt(d);
              if (!d.running && (!d.games || !d.games.length)) {
                fetch(GAMES_URL)
                  .then(function (r2) { return r2.json(); })
                  .then(function (g2) {
                    if (live && g2 && g2.ok && g2.games && g2.games.length) setFallbackGame(g2.games[0]);
                  })
                  .catch(function () {});
              }
            }
          })
          .catch(function () {});
      }
      load();
      var id = setInterval(load, 8000);
      return function () { live = false; clearInterval(id); };
    }, [hubVisible]);

    // Pick running game first; otherwise most recently played; otherwise first installed game.
    var spotlight = null;
    if (pt && pt.running) {
      spotlight = {
        id: pt.running.id,
        name: pt.running.name || pt.running.id,
        active: true,
        sessionSec: pt.running.sessionSec || 0,
        totalSec: pt.running.totalSec || 0,
        sessions: pt.running.sessions || 1,
        last: 'Now',
        hasIcon: !!pt.running.hasIcon
      };
    } else if (pt && Array.isArray(pt.games) && pt.games.length) {
      var recent = pt.games.slice().sort(function (a, b) {
        var la = String(a.last || ''), lb = String(b.last || '');
        if (lb !== la) return lb > la ? 1 : -1;
        return (b.sec || 0) - (a.sec || 0);
      })[0];
      spotlight = {
        id: recent.id,
        name: recent.name || recent.id,
        active: false,
        sessionSec: 0,
        totalSec: recent.sec || 0,
        sessions: recent.sessions || 0,
        last: recent.last || '',
        hasIcon: !!recent.hasIcon
      };
    } else if (fallbackGame) {
      spotlight = {
        id: fallbackGame.id,
        name: fallbackGame.name || fallbackGame.id,
        active: false,
        sessionSec: 0,
        totalSec: fallbackGame.sec || 0,
        sessions: 0,
        last: '',
        hasIcon: !!fallbackGame.hasIcon
      };
    }

    wh.onPressed(B.Cross, function () {
      if (!spotlight) return;
      wh.playSound('enter');
      wh.launch('psgm:play?id=' + spotlight.id);
    });
    wh.onPressed(B.Triangle, function () {
      if (!spotlight) return;
      wh.playSound('enter');
      wh.launch('psgamehub:main?titleId=' + spotlight.id);
    });

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 152;
    var tall = H >= 260;
    var showImg = settled && hubVisible && !props.editing && !!Image && spotlight && spotlight.hasIcon;
    var badge = spotlight ? (spotlight.active ? 'Playing' : 'Last played') : null;

    var body = [
      ce(wh.Title, { key: 't', iconId: cfg.iconId, badge: badge }, cfg.title || 'Now Playing')
    ];

    if (!pt && !fallbackGame) {
      body.push(ce(Label, { key: 'ld', style: styles.empty }, 'Checking active game...'));
    } else if (!spotlight) {
      body.push(ce(Label, { key: 'em', style: styles.empty }, 'No games found on console yet.'));
    } else {
      var coverStyle = tall ? styles.coverLg : styles.coverSm;
      body.push(
        ce(View, { key: 'hero', style: styles.hero },
          showImg
            ? ce(Image, { key: 'cover', source: { uri: ICON_URL + spotlight.id }, resizeMode: 'cover', style: coverStyle })
            : ce(View, { style: coverStyle }),
          ce(View, { style: styles.info },
            ce(Label, { style: tall ? styles.gameTitleLg : styles.gameTitle, numberOfLines: tall ? 2 : 1 },
              spotlight.name),
            ce(View, { style: styles.metaRow },
              ce(View, { style: styles.pill },
                ce(Label, { style: styles.pillTxt }, platformOf(spotlight.id))),
              spotlight.active
                ? ce(View, { style: styles.dot })
                : null,
              ce(Label, { style: spotlight.active ? styles.liveTxt : styles.dimTxt, numberOfLines: 1 },
                spotlight.active
                  ? ('Session ' + formatTime(spotlight.sessionSec) + '  |  Total ' + formatTime(spotlight.totalSec))
                  : (spotlight.totalSec > 0 ? ('Total ' + formatTime(spotlight.totalSec)) : 'Ready to launch')))))
      );

      if (tall) {
        body.push(
          ce(View, { key: 'st', style: styles.statsRow },
            ce(View, { style: styles.statCell },
              ce(Label, { style: [styles.statVal, spotlight.active ? styles.statValLive : null] },
                spotlight.active ? formatTime(spotlight.sessionSec) : (spotlight.last && spotlight.last !== '0000-00-00' ? spotlight.last : '-')),
              ce(Label, { style: styles.statCap }, spotlight.active ? 'Current session' : 'Last played')),
            ce(View, { style: styles.statCell },
              ce(Label, { style: styles.statVal }, formatTime(spotlight.totalSec)),
              ce(Label, { style: styles.statCap }, 'Total playtime')),
            ce(View, { style: styles.statCell },
              ce(Label, { style: styles.statVal }, spotlight.sessions > 0 ? String(spotlight.sessions) : '-'),
              ce(Label, { style: styles.statCap }, 'Sessions')))
        );
        body.push(
          ce(Label, { key: 'h', style: styles.hint, numberOfLines: 1 },
            spotlight.active ? 'X: Resume game   |   Triangle: Game Hub' : 'X: Launch game   |   Triangle: Game Hub')
        );
      }
    }

    return ce(View, { style: [styles.body, { width: W, height: H }] }, body);
  }

  wh.register(NowPlaying, {
    keyGuide: { enter: 'Launch', triangle: 'Game Hub' }
  });
})(globalThis.__wh);
