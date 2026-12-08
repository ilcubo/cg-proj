/* Figures 3-6 as live charts. Progressive enhancement: the page ships the
 * matching SVGs, and this script swaps each one for a Chart.js chart that
 * follows the page theme. Data comes from assets/chart-data.js, which
 * scripts/figures/chart_data.py generates from docs/results. */
(function () {
  'use strict';
  var D = window.CKMPM_FIGURES;
  var Chart = window.Chart;
  if (!D || !Chart) return;

  var SANS = 'system-ui, -apple-system, "Segoe UI", Roboto, sans-serif';
  var KERNELS = { q: 'Q', ck: 'CK' };
  var made = [];

  function css(name) {
    return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  }
  function theme() {
    return { ink: css('--ink'), muted: css('--muted'), hair: css('--hair'), paper: css('--paper'), q: css('--q'), ck: css('--ck') };
  }
  function rgb(hex) {
    var h = hex.replace('#', '');
    return [0, 2, 4].map(function (i) { return parseInt(h.substr(i, 2), 16); });
  }
  // t = 1 keeps colour a, t = 0 gives colour b
  function mix(a, b, t) {
    var x = rgb(a), y = rgb(b);
    return 'rgb(' + x.map(function (v, i) { return Math.round(v * t + y[i] * (1 - t)); }).join(',') + ')';
  }
  function hatch(kind, fill, line) {
    var c = document.createElement('canvas');
    c.width = c.height = 8;
    var g = c.getContext('2d');
    g.fillStyle = fill;
    g.fillRect(0, 0, 8, 8);
    g.strokeStyle = line;
    g.lineWidth = 1;
    g.beginPath();
    if (kind === '/') { g.moveTo(0, 8); g.lineTo(8, 0); g.moveTo(-2, 2); g.lineTo(2, -2); g.moveTo(6, 10); g.lineTo(10, 6); }
    if (kind === '\\') { g.moveTo(0, 0); g.lineTo(8, 8); g.moveTo(-2, 6); g.lineTo(2, 10); g.moveTo(6, -2); g.lineTo(10, 2); }
    if (kind === '-') { g.moveTo(0, 4); g.lineTo(8, 4); }
    if (kind === 'x') { g.moveTo(0, 0); g.lineTo(8, 8); g.moveTo(0, 8); g.lineTo(8, 0); }
    g.stroke();
    return g.createPattern(c, 'repeat');
  }

  function base(t, opts) {
    var o = {
      responsive: true,
      maintainAspectRatio: false,
      animation: false,
      font: { family: SANS, size: 12 },
      color: t.ink,
      plugins: { legend: { labels: { color: t.ink, usePointStyle: true, boxWidth: 8 } } }
    };
    for (var k in opts) o[k] = opts[k];
    return o;
  }
  function axis(t, title, extra) {
    var a = {
      title: { display: !!title, text: title, color: t.ink },
      ticks: { color: t.ink },
      grid: { color: t.hair },
      border: { color: t.muted }
    };
    for (var k in extra) a[k] = extra[k];
    return a;
  }
  function tip(t, cb) {
    return { backgroundColor: t.ink, titleColor: t.paper, bodyColor: t.paper, callbacks: cb };
  }

  function mount(figure, n, heights) {
    var plate = figure.querySelector('.plate');
    var img = plate.querySelector('img');
    var label = img ? img.getAttribute('alt') : '';
    plate.className = 'chart-set';
    plate.innerHTML = '';
    var out = [];
    for (var i = 0; i < n; i++) {
      var box = document.createElement('div');
      box.className = 'chart';
      box.style.height = heights + 'px';
      var canvas = document.createElement('canvas');
      canvas.setAttribute('role', 'img');
      canvas.setAttribute('aria-label', label);
      box.appendChild(canvas);
      plate.appendChild(box);
      out.push(canvas);
    }
    return { plate: plate, canvases: out };
  }
  function legend(plate, items) {
    var ul = document.createElement('ul');
    ul.className = 'chart-legend';
    items.forEach(function (it) {
      var li = document.createElement('li');
      var sw = document.createElement('span');
      sw.className = 'sw ' + it.cls;
      if (it.style) sw.setAttribute('style', it.style);
      li.appendChild(sw);
      li.appendChild(document.createTextNode(it.text));
      ul.appendChild(li);
    });
    plate.appendChild(ul);
  }

  /* Figure 3: CK / Q time ratio per case (same strategy G-link vs each at best plain) */
  function timeRatio(fig) {
    var m = mount(fig, 2, 360);
    var d = D.timeRatio;
    var shapes = ['circle', 'rectRot'];
    var panels = [
      { title: 'Same strategy (G-link)', key: 'gpus' },
      { title: 'Each kernel at its best plain strategy', key: 'best' }
    ];
    function draw() {
      var t = theme();
      return panels.map(function (panel, pi) {
        var ds = [{
          label: 'Q parity', data: d.cases.map(function () { return 1; }),
          borderColor: t.q, borderWidth: 1.5, pointRadius: 0, pointHoverRadius: 0, fill: false
        }];
        D.gpus.forEach(function (gpu, i) {
          ds.push({
            label: gpu, data: d[panel.key][gpu], showLine: false, pointStyle: shapes[i],
            pointRadius: 5.5, pointHoverRadius: 7.5, borderWidth: 1.5,
            backgroundColor: i ? t.paper : t.ck, borderColor: t.ck
          });
        });
        return new Chart(m.canvases[pi], {
          type: 'line',
          data: { labels: d.cases, datasets: ds },
          options: base(t, {
            scales: {
              x: axis(t, 'Scene and grid size'),
              y: axis(t, pi ? '' : 'CK / Q completed GPU time (<1: CK faster)', { min: 0.45, max: 1.68 })
            },
            plugins: {
              title: { display: true, text: panel.title, color: t.ink, font: { size: 13, weight: '600' } },
              legend: { position: 'bottom', labels: { color: t.ink, usePointStyle: true, boxWidth: 8 } },
              tooltip: tip(t, { label: function (c) { return c.dataset.label + ': ' + c.parsed.y.toFixed(4) + '×'; } })
            }
          })
        });
      });
    }
    made.push({ draw: draw });
  }

  /* Figure 4: cantilever tip error under refinement */
  function cantilever(fig) {
    var m = mount(fig, 1, 360);
    var d = D.cantilever;
    var labels = { id: 'valueLabels', afterDatasetsDraw: function (chart) {
      var t = theme(), g = chart.ctx;
      g.save();
      g.font = '12px ' + SANS;
      chart.data.datasets.forEach(function (ds, di) {
        chart.getDatasetMeta(di).data.forEach(function (pt, i) {
          g.fillStyle = ds.borderColor;
          g.textAlign = 'left';
          var v = ds.data[i];
          g.fillText((v >= 0 ? '+' : '') + v.toFixed(1) + '%', pt.x + 9, pt.y + (di ? 16 : -8));
        });
      });
      g.restore();
    } };
    function draw() {
      var t = theme();
      var ds = ['q', 'ck'].map(function (k, i) {
        return {
          label: KERNELS[k], data: d.errorPct[k], borderColor: t[k], backgroundColor: t[k],
          borderWidth: 2, borderDash: i ? [7, 4] : [], pointStyle: i ? 'rectRot' : 'circle',
          pointRadius: 6, pointHoverRadius: 8, tension: 0
        };
      });
      return new Chart(m.canvases[0], {
        type: 'line',
        data: { labels: d.cells.map(function (c) { return c + '³'; }), datasets: ds },
        plugins: [labels],
        options: base(t, {
          layout: { padding: { right: 56 } },
          scales: {
            x: axis(t, 'Grid resolution (cells)'),
            y: axis(t, 'Tip error vs. Timoshenko (%)', { min: -2.5, max: 32 })
          },
          plugins: {
            legend: { position: 'top', align: 'end', labels: { color: t.ink, usePointStyle: true, boxWidth: 8 } },
            tooltip: tip(t, { label: function (c) { return c.dataset.label + ': ' + (c.parsed.y >= 0 ? '+' : '') + c.parsed.y.toFixed(2) + '%'; } })
          }
        })
      });
    }
    made.push({ draw: draw });
  }

  /* Figure 5: where substep time goes, stacked passes, one chart per GPU */
  function passBreakdown(fig) {
    var m = mount(fig, 2, 360);
    var d = D.passBreakdown;
    var NAMES = ['Clear grid', 'Material', 'P2G', 'Grid update', 'G2P'];
    var HATCH = ['/', '-', '', 'x', '\\'];
    var TINT = [0.28, 0.5, 1, 0.72, 0.4];
    var top = 0;
    D.gpus.forEach(function (g) {
      d.gpus[g].forEach(function (b) {
        top = Math.max(top, d.passes.reduce(function (s, p) { return s + b.ms[p]; }, 0));
      });
    });
    var share = { id: 'p2gShare', afterDatasetsDraw: function (chart) {
      var t = theme(), gpu = chart.options.gpu, g = chart.ctx;
      var meta = chart.getDatasetMeta(2);
      g.save();
      g.font = 'bold 12px ' + SANS;
      g.textAlign = 'center';
      g.textBaseline = 'middle';
      g.fillStyle = t.paper;
      meta.data.forEach(function (bar, i) {
        var b = d.gpus[gpu][i];
        var total = d.passes.reduce(function (s, p) { return s + b.ms[p]; }, 0);
        g.fillText(Math.round(100 * b.ms.p2g / total) + '%', bar.x, (bar.y + bar.base) / 2);
      });
      g.restore();
    } };
    function draw() {
      var t = theme();
      return D.gpus.map(function (gpu, gi) {
        var bars = d.gpus[gpu];
        var ds = d.passes.map(function (p, pi) {
          return {
            label: NAMES[pi],
            data: bars.map(function (b) { return b.ms[p]; }),
            backgroundColor: bars.map(function (b) {
              var fill = mix(t[b.kernel], t.paper, TINT[pi]);
              return HATCH[pi] ? hatch(HATCH[pi], fill, t.ink) : fill;
            }),
            borderColor: t.ink, borderWidth: 0.6, barPercentage: 0.8, categoryPercentage: 0.9
          };
        });
        return new Chart(m.canvases[gi], {
          type: 'bar',
          data: {
            labels: bars.map(function (b) { return [KERNELS[b.kernel], b.scene]; }),
            datasets: ds
          },
          plugins: [share],
          options: base(t, {
            gpu: gpu,
            scales: {
              x: axis(t, '', { stacked: true, grid: { display: false } }),
              y: axis(t, gi ? '' : 'GPU pass time (ms/substep)', { stacked: true, min: 0, max: Math.ceil(top * 1.05 * 4) / 4 })
            },
            plugins: {
              title: { display: true, text: gpu.replace(/ · /, ' · '), color: t.ink, font: { size: 13, weight: '600' } },
              legend: { display: false },
              tooltip: tip(t, {
                label: function (c) { return c.dataset.label + ': ' + c.parsed.y.toFixed(3) + ' ms'; },
                footer: function (items) {
                  return 'Total: ' + items.reduce(function (s, c) { return s + c.parsed.y; }, 0).toFixed(3) + ' ms';
                }
              })
            }
          })
        });
      });
    }
    var item = { draw: draw, after: function () {
      var t = theme();
      var old = m.plate.querySelector('.chart-legend');
      if (old) old.remove();
      legend(m.plate, NAMES.map(function (n, i) {
        var c = HATCH[i] ? hatch(HATCH[i], mix(t.q, t.paper, TINT[i]), t.ink).toString() : '';
        return { text: n, cls: 'fill', style: 'background:' + mix(t.q, t.paper, TINT[i]) + ';' + (HATCH[i] ? 'background-image:repeating-linear-gradient(' + ({ '/': '135deg', '\\': '45deg', '-': '0deg', 'x': '45deg' })[HATCH[i]] + ',' + t.ink + ' 0 1px,transparent 1px 4px);' : '') };
      }));
    } };
    made.push(item);
  }

  /* Figure 6: P2G strategy dot plot, one chart per GPU */
  function strategies(fig) {
    var m = mount(fig, 2, 340);
    var d = D.strategies;
    var STRAT = ['glink', 'gcoop', 'satom', 'satomfx', 'satomfx-direct'];
    var SHAPE = { glink: 'circle', gcoop: 'rect', satom: 'triangle', satomfx: 'crossRot', 'satomfx-direct': 'rectRot' };
    var DY = { glink: 0.08, gcoop: -0.08, satom: 0.04, satomfx: 0, 'satomfx-direct': -0.04 };
    var KY = { q: 0.17, ck: -0.17 };
    function draw() {
      var t = theme();
      return D.gpus.map(function (gpu, gi) {
        var ds = [];
        ['q', 'ck'].forEach(function (k, ki) {
          d.cases.forEach(function (c, y) {
            var pts = STRAT.map(function (s) {
              var v = d.gpus[gpu][k][s][y];
              return v == null ? null : { x: v, y: y + KY[k] + DY[s] };
            }).filter(Boolean).sort(function (a, b) { return a.x - b.x; });
            ds.push({
              type: 'line', data: pts, showLine: true, pointRadius: 0, pointHoverRadius: 0,
              borderColor: mix(t[k], t.paper, 0.5), borderWidth: 1.5, borderDash: ki ? [5, 4] : [], tip: false
            });
          });
          STRAT.forEach(function (s) {
            ds.push({
              type: 'scatter', label: KERNELS[k] + ' ' + d.strategies[s], strat: s,
              data: d.cases.map(function (c, y) {
                var v = d.gpus[gpu][k][s][y];
                return v == null ? null : { x: v, y: y + KY[k] + DY[s] };
              }).filter(Boolean),
              pointStyle: SHAPE[s], pointRadius: 6, pointHoverRadius: 8,
              backgroundColor: t[k], borderColor: t[k], tip: true
            });
          });
        });
        var note = { id: 'note', afterDraw: function (chart) {
          if (gi) return;
          var a = chart.chartArea, g = chart.ctx;
          g.save();
          g.font = '12px ' + SANS;
          g.fillStyle = t.muted;
          g.textAlign = 'right';
          g.fillText('S-atom unsupported', a.right - 6, a.top + 14);
          g.restore();
        } };
        return new Chart(m.canvases[gi], {
          type: 'scatter',
          data: { datasets: ds },
          plugins: [note],
          options: base(t, {
            scales: {
              x: axis(t, 'GPU time (ms/substep)', {
                type: 'logarithmic', min: 0.15, max: 45,
                afterBuildTicks: function (s) { s.ticks = [0.25, 1, 4, 16].map(function (v) { return { value: v }; }); },
                ticks: { color: t.ink, callback: function (v) { return String(v); } }
              }),
              y: axis(t, '', {
                min: -0.55, max: d.cases.length - 0.45, grid: { display: false },
                afterBuildTicks: function (s) { s.ticks = d.cases.map(function (c, i) { return { value: i }; }); },
                ticks: { color: t.ink, callback: function (v) { return d.cases[v]; } }
              })
            },
            plugins: {
              title: { display: true, text: gpu, color: t.ink, font: { size: 13, weight: '600' } },
              legend: { display: false },
              tooltip: Object.assign(tip(t, {
                title: function (items) { return d.cases[Math.round(items[0].parsed.y)]; },
                label: function (c) { return c.dataset.label + ': ' + c.parsed.x.toFixed(4) + ' ms/substep'; }
              }), { filter: function (it) { return it.dataset.tip; } })
            }
          })
        });
      });
    }
    made.push({ draw: draw, after: function () {
      var t = theme();
      var old = m.plate.querySelector('.chart-legend');
      if (old) old.remove();
      legend(m.plate, [
        { text: 'Q', cls: 'line', style: 'border-color:' + t.q },
        { text: 'CK', cls: 'line dashed', style: 'border-color:' + t.ck },
        { text: 'G-link', cls: 'shape circle' },
        { text: 'G-coop (W=32)', cls: 'shape square' },
        { text: 'S-atom', cls: 'shape triangle' },
        { text: 'S-atom-fx (merged)', cls: 'shape cross' },
        { text: 'S-atom-fx (direct)', cls: 'shape diamond' }
      ]);
    } });
  }

  var builders = { 'time-ratio': timeRatio, 'cantilever-error': cantilever, 'pass-breakdown': passBreakdown, 'p2g-strategies': strategies };
  document.querySelectorAll('[data-chart]').forEach(function (fig) {
    var b = builders[fig.getAttribute('data-chart')];
    if (b) b(fig);
  });

  var live = [];
  function render() {
    live.forEach(function (c) { c.destroy(); });
    live = [];
    made.forEach(function (item) {
      var r = item.draw();
      live = live.concat(r);
      if (item.after) item.after();
    });
  }
  render();
  var mq = window.matchMedia('(prefers-color-scheme: dark)');
  if (mq.addEventListener) mq.addEventListener('change', render);
})();
