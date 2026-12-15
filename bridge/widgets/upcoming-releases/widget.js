// upcoming-releases v1.0.0 - Live upcoming PlayStation 5 & PS4 game releases
// from Metacritic's public finder JSON API (no API key, not on Sony DNS).
// Filters out Dec 31 placeholder TBA entries so only real confirmed dates show.
(function (wh) {
  var React = wh.React;
  var View = wh.View;
  var Label = wh.Label;
  var ce = React.createElement;
  var F = wh.FontSizePS;
  var B = wh.Button;

  var API_BASE = 'https://backend.metacritic.com/finder/metacritic/web?sortBy=date&productType=games&releaseType=coming-soon&limit=100';
  var PLAT_ID = { ps5: '1500000128', ps4: '1500000120' };
  var TIMEOUT_MS = 9000;
  var REFRESH_MS = 60 * 60 * 1000;
  var MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

  var styles = wh.StyleSheet.create({
    body: { flex: 1, padding: 16 },
    rowCompact: { flexDirection: 'row', alignItems: 'center', height: 28 },
    rowTall: { flexDirection: 'row', alignItems: 'center', height: 44 },
    left: { flex: 1, marginRight: 10 },
    title: { fontSize: F.Size3XSmall },
    metaRow: { flexDirection: 'row', alignItems: 'center', marginTop: 2 },
    ratingPill: {
      paddingHorizontal: 6, paddingVertical: 1, borderRadius: 4,
      backgroundColor: '#ffffff1c', marginRight: 6
    },
    ratingTxt: { fontSize: F.Size4XSmall },
    sub: { fontSize: F.Size4XSmall, opacity: 0.55, flex: 1 },
    right: { alignItems: 'flex-end', minWidth: 82 },
    days: { fontSize: F.Size3XSmall, color: '#93c5fd' },
    soon: { color: '#6ee7a8' },
    imminent: { color: '#fbbf24' },
    dateSub: { fontSize: F.Size4XSmall, opacity: 0.55 },
    dim: { fontSize: F.Size3XSmall, opacity: 0.6, marginTop: 10 }
  });

  function fetchJson(url) {
    return new Promise(function (resolve, reject) {
      var done = false;
      var ctl = typeof AbortController === 'function' ? new AbortController() : null;
      var timer = setTimeout(function () {
        if (done) return;
        done = true;
        if (ctl) { try { ctl.abort(); } catch (e) {} }
        reject(new Error('timeout'));
      }, TIMEOUT_MS);
      fetch(url, ctl ? { signal: ctl.signal } : undefined)
        .then(function (r) {
          if (!r.ok) throw new Error('HTTP ' + r.status);
          return r.json();
        })
        .then(function (d) {
          if (done) return;
          done = true;
          clearTimeout(timer);
          resolve(d);
        })
        .catch(function (e) {
          if (done) return;
          done = true;
          clearTimeout(timer);
          reject(e);
        });
    });
  }

  function parseIsoDate(str) {
    var m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(String(str || ''));
    if (!m) return null;
    return { y: +m[1], m: +m[2], d: +m[3], raw: str };
  }

  function daysUntil(dt, todayMs) {
    var target = new Date(dt.y, dt.m - 1, dt.d, 0, 0, 0).getTime();
    return Math.ceil((target - todayMs) / 86400000);
  }

  function formatShortDate(dt) {
    return (MONTHS[dt.m - 1] || '') + ' ' + dt.d;
  }

  function formatCountdown(days) {
    if (days <= 0) return 'Today!';
    if (days === 1) return 'Tomorrow';
    return 'in ' + days + 'd';
  }

  function normalizeItems(rawItems, mode) {
    var now = new Date();
    var todayMs = new Date(now.getFullYear(), now.getMonth(), now.getDate(), 0, 0, 0).getTime();
    var seen = {};
    var out = [];

    for (var i = 0; i < rawItems.length; i++) {
      var it = rawItems[i];
      if (!it || !it.title || !it.releaseDate) continue;
      var dt = parseIsoDate(it.releaseDate);
      if (!dt) continue;
      // Skip Dec 31 placeholder TBA dates used by Metacritic for unscheduled games.
      if (dt.m === 12 && dt.d === 31) continue;
      var diff = daysUntil(dt, todayMs);
      if (diff < 0) continue;

      var key = String(it.slug || it.title).toLowerCase();
      if (seen[key]) continue;
      seen[key] = 1;

      var hasRating = !!(it.rating && String(it.rating).trim());
      var hasImg = !!(it.image && it.image.bucketPath);
      var hasDesc = !!(it.description && String(it.description).trim());
      var genre = (Array.isArray(it.genres) && it.genres[0] && it.genres[0].name) ? String(it.genres[0].name) : '';

      if (mode === 'major' && !hasRating) continue;
      if (mode === 'all' && !hasImg && !hasDesc && !hasRating) continue;

      out.push({
        id: String(it.id || key),
        title: String(it.title),
        date: dt,
        days: diff,
        rating: hasRating ? String(it.rating) : '',
        genre: genre
      });
    }

    out.sort(function (a, b) {
      if (a.days !== b.days) return a.days - b.days;
      return a.title.localeCompare(b.title);
    });
    return out;
  }

  // Module-level cache keyed by platform so revisiting Welcome Hub is instant.
  var memCache = {};

  function loadReleases(platform) {
    var pid = PLAT_ID[platform] || PLAT_ID.ps5;
    var url0 = API_BASE + '&gamePlatformIds=' + pid + '&offset=0';
    var url1 = API_BASE + '&gamePlatformIds=' + pid + '&offset=100';
    var url2 = API_BASE + '&gamePlatformIds=' + pid + '&offset=200';
    return Promise.all([
      fetchJson(url0),
      fetchJson(url1).catch(function () { return null; }),
      fetchJson(url2).catch(function () { return null; })
    ]).then(function (pages) {
      var all = [];
      for (var i = 0; i < pages.length; i++) {
        var items = pages[i] && pages[i].data && pages[i].data.items;
        if (Array.isArray(items)) all = all.concat(items);
      }
      return all;
    });
  }

  function UpcomingReleases(props) {
    var settings = props.settings || {};
    var mode = settings.mode === 'all' ? 'all' : 'major';
    var platform = settings.platform === 'ps4' ? 'ps4' : 'ps5';
    var hubVisible = props.hubVisible !== false;

    var cached = memCache[platform];
    var rs = React.useState(cached ? cached.items : null), raw = rs[0], setRaw = rs[1];
    var es = React.useState(null), err = es[0], setErr = es[1];
    var ns = React.useState(0), nonce = ns[0], setNonce = ns[1];

    React.useEffect(function () {
      if (!hubVisible) return;
      var live = true;
      var entry = memCache[platform];
      if (entry && nonce === 0 && (Date.now() - entry.at) < REFRESH_MS) {
        setRaw(entry.items);
        setErr(null);
        return;
      }
      function fetchAll() {
        loadReleases(platform)
          .then(function (items) {
            if (!live) return;
            memCache[platform] = { items: items, at: Date.now() };
            setRaw(items);
            setErr(null);
          })
          .catch(function (e) {
            if (live) setErr((e && e.message) || 'offline');
          });
      }
      fetchAll();
      var id = setInterval(fetchAll, REFRESH_MS);
      return function () { live = false; clearInterval(id); };
    }, [hubVisible, platform, nonce]);

    wh.onPressed(B.Square, function () {
      delete memCache[platform];
      setNonce(function (v) { return v + 1; });
      wh.playSound('enter');
    });

    var list = raw ? normalizeItems(raw, mode) : [];
    // If major filter returns very few items (e.g. PS4), fall back gracefully to all confirmed dates.
    var usedFallback = false;
    if (raw && mode === 'major' && list.length === 0) {
      list = normalizeItems(raw, 'all');
      usedFallback = true;
    }

    var cfg = props.config || {};
    var W = (props && props.width) || 504;
    var H = (props && props.height) || 328;
    var compact = H < 240;
    var rowH = compact ? 28 : 44;
    var bottomPad = props.focused ? 44 : 12;
    var maxRows = Math.max(1, Math.floor((H - 32 - 44 - bottomPad) / rowH));
    var pager = wh.usePages ? wh.usePages(list.length, maxRows, { interval: 7000 }) : null;
    var from = pager ? pager.first : 0;
    var end = pager ? pager.end : Math.min(list.length, maxRows);
    var visible = list.slice(from, end);

    var platLabel = platform === 'ps4' ? 'PS4' : 'PS5';
    var badge = (pager && pager.label) || (list.length ? (platLabel + '  ' + list.length) : platLabel);

    var body = [
      ce(wh.Title, {
        key: 't',
        iconId: cfg.iconId,
        badge: badge,
        style: { marginBottom: 4 }
      }, cfg.title || 'Upcoming Releases')
    ];

    if (!raw && !err) {
      body.push(ce(Label, { key: 'ld', style: styles.dim }, 'Loading upcoming ' + platLabel + ' releases...'));
    } else if (!raw && err) {
      body.push(ce(Label, { key: 'er', style: styles.dim, numberOfLines: 2 },
        'Could not load releases (' + err + '). Press Square to retry.'));
    } else if (!list.length) {
      body.push(ce(Label, { key: 'em', style: styles.dim, numberOfLines: 2 },
        'No confirmed upcoming ' + platLabel + ' release dates found.'));
    } else {
      for (var i = 0; i < visible.length; i++) {
        var ev = visible[i];
        var dStyle = ev.days <= 3 ? styles.imminent : (ev.days <= 14 ? styles.soon : null);
        body.push(
          ce(View, { key: ev.id, style: compact ? styles.rowCompact : styles.rowTall },
            ce(View, { style: styles.left },
              ce(Label, { style: styles.title, numberOfLines: 1 }, ev.title),
              !compact
                ? ce(View, { style: styles.metaRow },
                    ev.rating
                      ? ce(View, { style: styles.ratingPill }, ce(Label, { style: styles.ratingTxt }, ev.rating))
                      : null,
                    ce(Label, { style: styles.sub, numberOfLines: 1 },
                      ev.genre || (usedFallback ? platLabel : (platLabel + ' Release'))))
                : null),
            ce(View, { style: styles.right },
              ce(Label, { style: [styles.days, dStyle] }, formatCountdown(ev.days)),
              !compact
                ? ce(Label, { style: styles.dateSub }, formatShortDate(ev.date))
                : null))
        );
      }
    }

    return ce(View, { style: [styles.body, { width: W, height: H }] }, body);
  }

  wh.register(UpcomingReleases, {
    keyGuide: function (st) {
      return { square: 'Refresh', options: st.settings ? 'Settings' : null };
    }
  });
})(globalThis.__wh);
