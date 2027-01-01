#!/bin/sh
# Regenerates deterministic local benchmark pages. Run from this directory.
set -eu
cd "$(dirname "$0")"

cat > baseline.html <<'EOF'
<!doctype html><html><head><meta charset="utf-8"><title>Bench baseline</title>
<style>body{font:16px/1.5 sans-serif;max-width:72ch;margin:32px auto;padding:0 16px}</style></head>
<body><h1>Baseline</h1><p>Small control page used to isolate WebKit startup and chrome cost.</p>
<p><a href="long-article.html">Long article</a> · <a href="wide-table.html">Wide table</a> · <a href="infinite.html">Infinite scroll</a></p></body></html>
EOF

{
  printf '%s\n' '<!doctype html><html><head><meta charset="utf-8"><title>Bench long article</title>'
  printf '%s\n' '<style>body{font:17px/1.6 Georgia,serif;max-width:76ch;margin:32px auto;padding:0 16px} h2{margin-top:2em} p{margin:1em 0}</style></head><body><h1>Very long article</h1>'
  i=0
  while [ "$i" -lt 900 ]; do
    printf '<h2 id="s%s">Section %s</h2>\n' "$i" "$i"
    j=0
    while [ "$j" -lt 5 ]; do
      printf '<p id="p%s-%s">Paragraph %s.%s — Long-form documents stress layout, paint, and scroll handling. The quick brown fox jumps over the lazy dog while the browser keeps input latency low across thousands of nodes. Scroll with j/k, gg/G and Ctrl-d/u to compare frame pacing against a native WebKitGTK reference browser.</p>\n' "$i" "$j" "$i" "$j"
      j=$((j + 1))
    done
    i=$((i + 1))
  done
  printf '%s\n' '</body></html>'
} > long-article.html

{
  printf '%s\n' '<!doctype html><html><head><meta charset="utf-8"><title>Bench wide table</title>'
  printf '%s\n' '<style>body{font:14px/1.4 system-ui,sans-serif;margin:0;padding:16px} table{border-collapse:collapse;width:100%} td,th{border-bottom:1px solid #ccc;padding:4px 8px;text-align:left} thead th{position:sticky;top:0;background:#f4f4f4}</style></head><body><h1>Wide table</h1><table><thead><tr><th>#</th><th>Name</th><th>Status</th><th>Owner</th><th>Updated</th><th>Notes</th></tr></thead><tbody>'
  i=0
  while [ "$i" -lt 6000 ]; do
    printf '<tr><td>%s</td><td>Item %s</td><td>%s</td><td>team-%s</td><td>2027-01-%02d</td><td>Row %s with some repeated descriptive text for layout width.</td></tr>\n' "$i" "$i" "$([ $((i % 3)) -eq 0 ] && echo active || echo idle)" "$((i % 17))" "$((i % 28 + 1))" "$i"
    i=$((i + 1))
  done
  printf '%s\n' '</tbody></table></body></html>'
} > wide-table.html

cat > infinite.html <<'EOF'
<!doctype html><html><head><meta charset="utf-8"><title>Bench infinite scroll</title>
<style>body{font:15px/1.5 system-ui,sans-serif;margin:0}header{position:sticky;top:0;background:#fff;border-bottom:1px solid #ddd;padding:12px 16px}.item{padding:12px 16px;border-bottom:1px solid #eee;min-height:64px}</style></head>
<body><header id="h">Infinite feed — loaded <span id="count">200</span> items</header><main id="feed"></main>
<script>
(function(){
  var feed = document.getElementById('feed');
  var countEl = document.getElementById('count');
  var total = 0;
  function add(n){
    var frag = document.createDocumentFragment();
    for (var i=0;i<n;i++){
      var d=document.createElement('article');d.className='item';
      d.textContent='Feed item '+(++total)+' — '+Array(12).join('content ');
      frag.appendChild(d);
    }
    feed.appendChild(frag);countEl.textContent=String(total);
  }
  add(200);
  var busy=false;
  window.addEventListener('scroll', function(){
    if (busy) return;
    if (window.innerHeight + window.scrollY > document.documentElement.scrollHeight - 600) {
      busy=true;
      setTimeout(function(){ add(200); busy=false; }, 30);
    }
  }, {passive:true});
})();
</script></body></html>
EOF

echo "generated: baseline.html long-article.html wide-table.html infinite.html"
