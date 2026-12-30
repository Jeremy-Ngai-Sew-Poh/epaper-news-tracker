async function fetchYahooTicker(symbol, decimals = 2, includeHistory = false) {
  try {
    const encoded = encodeURIComponent(symbol);
    const range = includeHistory ? "10d" : "1d";
    const url = `https://query1.finance.yahoo.com/v8/finance/chart/${encoded}?range=${range}&interval=1d`;
    const res = await fetch(url, {
      headers: { "User-Agent": "Mozilla/5.0" }
    });

    if (!res.ok) throw new Error(`HTTP ${res.status}`);

    const data = await res.json();
    const result = data?.chart?.result?.[0];
    const meta = result?.meta;
    if (!meta || meta.regularMarketPrice == null) throw new Error("No market data");

    const price = Number(meta.regularMarketPrice.toFixed(decimals));
    let prev = meta.chartPreviousClose ?? meta.previousClose ?? price;
    let history;

    if (includeHistory) {
      const timestamps = result?.timestamp || [];
      const closes = result?.indicators?.quote?.[0]?.close || [];
      const currentDay = new Date((meta.regularMarketTime || Date.now() / 1000) * 1000)
        .toISOString()
        .slice(0, 10);

      const pastBars = timestamps
        .map((ts, i) => ({
          date: new Date(ts * 1000).toISOString().slice(0, 10),
          rate: closes[i]
        }))
        .filter(bar => bar.rate != null && bar.date !== currentDay);

      const recent4 = pastBars
        .slice(-4)
        .reverse()
        .map(bar => ({
          date: bar.date,
          rate: Number(bar.rate.toFixed(decimals))
        }));

      history = [{ date: currentDay, rate: price }, ...recent4];

      if (recent4.length > 0) {
        prev = recent4[0].rate;
      }
    }

    const changePct = prev !== 0 ? ((price - prev) / prev) * 100 : 0;

    const output = {
      price: price,
      change_pct: Number(changePct.toFixed(2)),
      direction: changePct > 0.005 ? "up" : changePct < -0.005 ? "down" : "flat"
    };

    if (includeHistory) {
      output.history = history;
    }

    return output;
  } catch (err) {
    return { error: err.message };
  }
}

function extractRssHeadlines(xml, sourceName, limit = 5) {
  if (!xml) return "";
  const items = [...xml.matchAll(/<item>([\s\S]*?)<\/item>/g)].slice(0, limit);
  return items.map(m => {
    const block = m[1];
    const clean = (tag) => {
      const match = block.match(new RegExp(`<${tag}[^>]*>([\\s\\S]*?)<\\/${tag}>`));
      if (!match) return "";
      return match[1].replace(/<!\[CDATA\[([\s\S]*?)\]\]>/g, "$1").replace(/<[^>]+>/g, "").trim();
    };
    return `[${sourceName}] ${clean("title")}: ${clean("description")}`;
  }).join("\n");
}

async function fetchGeminiWithRetry(url, apiKey, body, maxAttempts = 3, stats = null) {
  let lastError;
  for (let attempt = 1; attempt <= maxAttempts; attempt++) {
    if (stats) stats.attempts++;
    let shouldRetry = false;
    try {
      const res = await fetch(url, {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          "x-goog-api-key": apiKey
        },
        body: JSON.stringify(body)
      });

      if (res.ok) return await res.json();

      const errBody = await res.json().catch(() => ({}));
      lastError = new Error(`Gemini Error (${res.status}): ${errBody?.error?.message || res.statusText}`);

      if ([429, 500, 502, 503, 504].includes(res.status)) {
        shouldRetry = true;
      } else {
        throw lastError;
      }
    } catch (err) {
      if (!shouldRetry && err === lastError) throw err;
      lastError = err;
      shouldRetry = true;
    }

    if (attempt < maxAttempts && shouldRetry) {
      console.warn({ event: "gemini_retry", attempt, error: lastError.message });
      await new Promise(resolve => setTimeout(resolve, attempt * 2000)); //2s,then 4s delay
    }
  }
  throw lastError;
}

function timingSafeEqualStr(a, b) {
  const enc = new TextEncoder();
  const ab = enc.encode(a);
  const bb = enc.encode(b);
  if (ab.byteLength !== bb.byteLength) return false;
  return crypto.subtle.timingSafeEqual(ab, bb);
}

const LIPO_CURVE = [
  [4.20, 100], [4.11, 90], [4.02, 80], [3.95, 70], [3.87, 60],
  [3.84, 50],  [3.80, 40], [3.77, 30], [3.73, 20], [3.69, 10],
  [3.61, 5],   [3.30, 0]
];

function batVoltageToPct(v) {
  if (v === null || !Number.isFinite(v)) return null;
  if (v >= LIPO_CURVE[0][0]) return 100;
  if (v <= LIPO_CURVE[LIPO_CURVE.length - 1][0]) return 0;

  for (let i = 0; i < LIPO_CURVE.length - 1; i++) {
    const [vHigh, pHigh] = LIPO_CURVE[i];
    const [vLow, pLow] = LIPO_CURVE[i + 1];
    if (v >= vLow && v <= vHigh) {
      return Math.round(pLow + ((v - vLow) / (vHigh - vLow)) * (pHigh - pLow));
    }
  }
  return null;
}

const MIN_TITLE = 55, MAX_TITLE = 65;
const MIN_SUM = 300, MAX_SUM = 330;
const MAX_LEN_RETRIES = 2; 

function parseCleanNews(gemData) {
  const rawText = gemData?.candidates?.[0]?.content?.parts?.[0]?.text;
  if (!rawText) throw new Error("Gemini returned empty content");

  const parsed = JSON.parse(rawText);
  const list = Array.isArray(parsed) ? parsed : parsed?.news;
  if (!Array.isArray(list) || list.length < 2) {
    throw new Error("Gemini returned fewer than 2 news items");
  }

  return list.slice(0, 2).map(item => ({
    title: String(item.title || "").replace(/["'“”‘’]/g, "").trim(),
    summary: String(item.summary || "").replace(/["'“”‘’]/g, "").trim(),
    source: String(item.source || "WORLD NEWS").replace(/["'“”‘’]/g, "").trim()
  }));
}

function evaluateNewsLength(items) {
  const issues = [];
  let totalError = 0;

  const checkField = (label, len, min, max) => {
    if (len >= min && len <= max) return 0;
    const target = Math.round((min + max) / 2);
    const gap = len < min ? min - len : len - max;
    const action = len < min ? `add ~${target - len}` : `cut ~${len - target}`;
    issues.push(`${label} is ${len} chars (need ${min}-${max}; ${action} chars)`);
    return gap;
  };

  items.forEach((item, i) => {
    totalError += checkField(`Story ${i + 1} title`, item.title.length, MIN_TITLE, MAX_TITLE);
    totalError += checkField(`Story ${i + 1} summary`, item.summary.length, MIN_SUM, MAX_SUM);
  });

  return { issues, totalError };
}

export default {
  async fetch(request, env) {
    if (request.method !== "GET") {
      return new Response("Method Not Allowed", { status: 405 });
    }

    const url = new URL(request.url);
    if (url.pathname !== "/") {
      return new Response("Not Found", { status: 404 });
    }

    if (!env.PULSE_TOKEN) {
      console.error(new Error("Missing PULSE_TOKEN secret"));
      return new Response("Server misconfigured", { status: 500 });
    }

    const token = request.headers.get("X-Pulse-Token") || "";
    if (!timingSafeEqualStr(token, env.PULSE_TOKEN)) {
      console.warn({ event: "auth_failed", path: url.pathname });
      return new Response("Unauthorized", { status: 401 });
    }

    const reqStart = Date.now();
    const gemStats = { attempts: 0 };
    const logCtx = {
      event: "pulse_summary",
      ok: false,
      geminiAttempts: 0
    };

    const numHeader = (name) => {
      const raw = request.headers.get(name);
      if (raw === null || raw.trim() === "") return null;
      const n = Number(raw);
      return Number.isFinite(n) ? n : null;
    };

    const parseDiag = (raw) => {
      if (!raw) return {};
      const out = {};
      for (const pair of raw.split(";")) {
        const eq = pair.indexOf("=");
        if (eq === -1) continue;
        const k = pair.slice(0, eq).trim();
        const rawVal = pair.slice(eq + 1).trim();
        if (!k || rawVal === "") continue;
        const v = Number(rawVal);
        if (Number.isFinite(v)) out[k] = v;
      }
      return out;
    };

    const batV = numHeader("X-Battery-V");
    const diag = parseDiag(request.headers.get("X-Pulse-Diag"));

    logCtx.device = {
      batV,
      batPct: batVoltageToPct(batV),
      batState: numHeader("X-Bat-State"),
      failCount: numHeader("X-Fail-Count"),
      resetReason: numHeader("X-Reset-Reason"),
      rssi: numHeader("X-Wifi-Rssi"),
      fw: request.headers.get("X-Fw-Version") || null,
      prevAwakeMs: diag.prevMs ?? null,
      rawAdc: diag.adc ?? null,
      lifeBoots: diag.life ?? null,
      cycleBoots: diag.cyc ?? null,
      dieTempC: diag.t ?? null,
      wakeDriftSec: diag.drift ?? null
    };

    try {
      const iqairUrl = `https://api.airvisual.com/v2/nearest_city?lat=YOUR_LAT&lon=YOUR_LON&key=${env.IQAIR_KEY}`;
      const bbcUrl = "https://feeds.bbci.co.uk/news/world/rss.xml";
      const cnaUrl = "https://www.channelnewsasia.com/api/v1/rss-outbound-feed?_format=xml&category=6311";
      const rssHeaders = { headers: { "User-Agent": "Mozilla/5.0" } };

      const [iqRes, usdMyr, sgdMyr, klci, sp500, gold, bbcRes, cnaRes] = await Promise.all([
        fetch(iqairUrl),
        fetchYahooTicker("USDMYR=X", 3, true),
        fetchYahooTicker("SGDMYR=X", 3),
        fetchYahooTicker("^KLSE", 0),
        fetchYahooTicker("^GSPC", 0),
        fetchYahooTicker("GC=F", 0),
        fetch(bbcUrl, rssHeaders),
        fetch(cnaUrl, rssHeaders)
      ]);

      const markets = {
        usd_myr: usdMyr,
        sgd_myr: sgdMyr,
        fbm_klci: klci,
        sp_500: sp500,
        gold: gold
      };
      logCtx.parallelMs = Date.now() - reqStart;
      logCtx.iqairStatus = iqRes.status;
      logCtx.bbcStatus = bbcRes.status;
      logCtx.cnaStatus = cnaRes.status;
      logCtx.marketErrors = Object.entries(markets)
        .filter(([, v]) => v?.error)
        .map(([k]) => k);

      const iqJson = await iqRes.json().catch(() => ({}));
      if (!iqRes.ok || iqJson.status !== "success") {
        throw new Error(`IQAir Error: ${iqJson.data?.message || iqRes.status}`);
      }

      const headlines = [
        extractRssHeadlines(bbcRes.ok ? await bbcRes.text() : "", "BBC WORLD", 12),
        extractRssHeadlines(cnaRes.ok ? await cnaRes.text() : "", "CNA WORLD", 12)
      ].filter(Boolean).join("\n");

      if (!headlines) {
        throw new Error(`RSS Error: BBC ${bbcRes.status}, CNA ${cnaRes.status}`);
      }

      const prompt = `From the headlines below, select exactly 2 distinct stories about science, space, technology, clean energy, medicine, or non-political business/infrastructure.
Exclude: politics, politicians, tariffs, elections, crime, drugs, war, protests, disasters, and celebrity gossip.
Formatting rules:
- Title: 8 to 11 words (${MIN_TITLE} to ${MAX_TITLE} characters), informative and specific.
- Summary: 44 to 50 words (${MIN_SUM} to ${MAX_SUM} characters). Explain the core context clearly using only facts present in the snippet; do not invent numbers or details.
- Never repeat the same story or use quotation marks/apostrophes.

Headlines:
${headlines}`;

      const gemUrl = "GEMINI_URL_PLACEHOLDER"; // Replace with actual Gemini API URL
      const gemBody = {
        contents: [{ parts: [{ text: prompt }] }],
        generationConfig: {
          responseMimeType: "application/json",
          responseSchema: {
            type: "OBJECT",
            properties: {
              news: {
                type: "ARRAY",
                items: {
                  type: "OBJECT",
                  properties: {
                    title: { type: "STRING" },
                    summary: { type: "STRING" },
                    source: { type: "STRING" }
                  },
                  required: ["title", "summary", "source"]
                }
              }
            },
            required: ["news"]
          }
        }
      };

      const gemStart = Date.now();
      let cleanNews = [];
      let lenRetries = 0;
      let bestEval = { issues: [], totalError: Infinity };

      try {
        for (let i = 0; i < 2; i++) {
          const gemData = await fetchGeminiWithRetry(gemUrl, env.GEMINI_API_KEY, gemBody, 2, gemStats);
          try {
            cleanNews = parseCleanNews(gemData);
            break;
          } catch (parseErr) {
            console.warn({ event: "news_parse_retry", attempt: i + 1, error: parseErr.message });
            if (i === 1) throw parseErr;
          }
        }
        bestEval = evaluateNewsLength(cleanNews);

        while (bestEval.issues.length > 0 && lenRetries < MAX_LEN_RETRIES) {
          lenRetries++;
          const fixPrompt = `${prompt}

Your previous draft missed the character count checks:
- ${bestEval.issues.join("\n- ")}

Previous draft:
${JSON.stringify({ news: cleanNews })}

Rewrite ONLY the flagged fields to hit the target ranges. Keep the same 2 stories and sources, and do not invent unsupported facts.`;

          const retryBody = { ...gemBody, contents: [{ parts: [{ text: fixPrompt }] }] };
          try {
            const retryData = await fetchGeminiWithRetry(gemUrl, env.GEMINI_API_KEY, retryBody, 1, gemStats);
            const candidate = parseCleanNews(retryData);
            const candEval = evaluateNewsLength(candidate);

            if (candEval.totalError < bestEval.totalError) {
              cleanNews = candidate;
              bestEval = candEval;
            }
          } catch (retryErr) {
            console.warn({ event: "len_retry_failed", retry: lenRetries, error: retryErr.message });
            break; 
          }
        }
      } finally {
        logCtx.geminiMs = Date.now() - gemStart;
        logCtx.geminiAttempts = gemStats.attempts;
        logCtx.lenRetries = lenRetries;
      }

      const current = iqJson.data.current;
      const payload = {
        weather: {
          city: iqJson.data.city,
          temp: Math.round(current.weather.tp),
          icon: current.weather.ic
        },
        air_quality: {
          aqi: current.pollution.aqius,
          main_pollutant: current.pollution.mainus
        },
        markets: markets,
        news: cleanNews
      };

      logCtx.newsCount = cleanNews.length;
      logCtx.titleLens = cleanNews.map(n => n.title.length);
      logCtx.summaryLens = cleanNews.map(n => n.summary.length);
      logCtx.lenPassed = bestEval.issues.length === 0;
      logCtx.ok = true;
      logCtx.totalMs = Date.now() - reqStart;
      console.log(logCtx);

      return new Response(JSON.stringify(payload, null, 2), {
        headers: { "Content-Type": "application/json" }
      });
    } catch (err) {
      logCtx.totalMs = Date.now() - reqStart;
      logCtx.error = err.message;
      console.log(logCtx);
      console.error(err);

      return new Response(JSON.stringify({ error: err.message }, null, 2), {
        status: 500,
        headers: { "Content-Type": "application/json" }
      });
    }
  }
};