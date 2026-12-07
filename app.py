#!/usr/bin/env python3
"""
Raspberry Pi airport display backend.

- Aircraft come from your local ADS-B receiver (readsb / dump1090-fa / tar1090)
  or, optionally, from the airplanes.live network API.
- Weather (wind, temp, dewpoint, altimeter) comes from the airport's latest METAR
  (aviationweather.gov). ADS-B itself carries no weather, so METAR is the
  standard source for those values.
"""
import json
import math
import os
import time
from datetime import datetime, timezone

import requests
from flask import Flask, jsonify, send_from_directory

BASE = os.path.dirname(os.path.abspath(__file__))
UA = {"User-Agent": "pi-airport-display/1.0"}

with open(os.path.join(BASE, "config.json")) as f:
    CFG = json.load(f)

app = Flask(__name__, static_folder=os.path.join(BASE, "static"), static_url_path="/static")

R_NM = 3440.065


def haversine_nm(lat1, lon1, lat2, lon2):
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dphi = p2 - p1
    dl = math.radians(lon2 - lon1)
    a = math.sin(dphi / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * R_NM * math.asin(math.sqrt(a))


def bearing_deg(lat1, lon1, lat2, lon2):
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dl = math.radians(lon2 - lon1)
    y = math.sin(dl) * math.cos(p2)
    x = math.cos(p1) * math.sin(p2) - math.sin(p1) * math.cos(p2) * math.cos(dl)
    return (math.degrees(math.atan2(y, x)) + 360) % 360


# ---------------------------------------------------------------- weather
_metar_cache = {"t": 0, "data": None}


def get_metar():
    ttl = CFG.get("metar_refresh_seconds", 120)
    if _metar_cache["data"] and time.time() - _metar_cache["t"] < ttl:
        return _metar_cache["data"]
    icao = CFG["airport"]["icao"]
    try:
        r = requests.get(
            "https://aviationweather.gov/api/data/metar",
            params={"ids": icao, "format": "json"},
            headers=UA,
            timeout=10,
        )
        r.raise_for_status()
        rows = r.json()
        if not rows:
            raise ValueError("no METAR returned for " + icao)
        m = rows[0]
        altim = m.get("altim")
        if altim is not None and altim > 100:  # hPa -> inHg
            altim = altim * 0.0295300
        temp_c = m.get("temp")
        dew_c = m.get("dewp")
        out = {
            "ok": True,
            "station": m.get("icaoId", icao),
            "raw": m.get("rawOb"),
            "wdir": m.get("wdir"),  # int or "VRB"
            "wspd": m.get("wspd"),
            "wgst": m.get("wgst"),
            "temp_c": temp_c,
            "temp_f": None if temp_c is None else temp_c * 9 / 5 + 32,
            "dewp_c": dew_c,
            "dewp_f": None if dew_c is None else dew_c * 9 / 5 + 32,
            "altim_inhg": None if altim is None else round(altim, 2),
            "visib": m.get("visib"),
            "flt_cat": m.get("fltCat"),
            "obs_time": m.get("reportTime") or m.get("obsTime"),
        }
        _metar_cache.update(t=time.time(), data=out)
        return out
    except Exception as e:  # keep showing stale data if we have it
        if _metar_cache["data"]:
            stale = dict(_metar_cache["data"])
            stale["stale"] = True
            return stale
        return {"ok": False, "error": str(e)}


# ------------------------------------------- flight category of map airports
_cats_cache = {"t": 0, "data": {}}


def get_airport_cats():
    """{ICAO: VFR/MVFR/IFR/LIFR} from one multi-station METAR request.
    Stations with no current METAR (or no visibility) are simply left out -> gray dot."""
    ttl = CFG.get("map_wx_refresh_seconds", 300)
    if _cats_cache["data"] and time.time() - _cats_cache["t"] < ttl:
        return _cats_cache["data"]
    ids = [a["icao"] for a in CFG.get("map_airports", [])] + [CFG["airport"]["icao"]]
    ids = list(dict.fromkeys(ids))
    try:
        r = requests.get("https://aviationweather.gov/api/data/metar",
                         params={"ids": ",".join(ids), "format": "json"}, headers=UA, timeout=10)
        r.raise_for_status()
        rows = sorted(r.json(), key=lambda m: m.get("obsTime") or 0)  # newest obs wins
        cats = {}
        for m in rows:
            cat = m.get("fltCat")
            if not cat:
                vis = _parse_vis(m.get("visib"))
                if vis is None:
                    cats.pop(m.get("icaoId"), None)
                    continue
                cat = _flight_cat(vis, m.get("clouds"), m.get("vertVis"))
            cats[m.get("icaoId")] = cat
        _cats_cache.update(t=time.time(), data=cats)
        return cats
    except Exception as e:
        print("airport category fetch failed:", e)
        return _cats_cache["data"]


# -------------------------------------------------------------------- TAF
_taf_cache = {"t": 0, "data": None}


def _parse_vis(v):
    """'6+' / 'P6SM' / '1 1/2' / 0.5 -> statute miles as float (None if unknown)."""
    if v is None:
        return None
    s = str(v).replace("+", "").replace("P", "").replace("SM", "").strip()
    try:
        total = 0.0
        for part in s.split():
            if "/" in part:
                n, d = part.split("/")
                total += float(n) / float(d)
            else:
                total += float(part)
        return total
    except ValueError:
        return None


def _flight_cat(vis, clouds, vv):
    ceil = None
    for c in clouds or []:
        if c.get("cover") in ("BKN", "OVC", "OVX") and c.get("base") is not None:
            ceil = c["base"] if ceil is None else min(ceil, c["base"])
    if vv is not None:
        vv = vv * 100 if vv < 100 else vv
        ceil = vv if ceil is None else min(ceil, vv)
    if (vis is not None and vis < 1) or (ceil is not None and ceil < 500):
        return "LIFR"
    if (vis is not None and vis < 3) or (ceil is not None and ceil < 1000):
        return "IFR"
    if (vis is not None and vis <= 5) or (ceil is not None and ceil <= 3000):
        return "MVFR"
    return "VFR"


def _z(ts, day=False):
    d = datetime.fromtimestamp(ts, timezone.utc)
    return d.strftime("%d/%H%MZ") if day else d.strftime("%H%MZ")


def get_taf():
    ttl = CFG.get("taf_refresh_seconds", 600)
    if _taf_cache["data"] and time.time() - _taf_cache["t"] < ttl:
        return _taf_cache["data"]
    icao = CFG.get("taf_icao") or CFG["airport"]["icao"]
    try:
        r = requests.get("https://aviationweather.gov/api/data/taf",
                         params={"ids": icao, "format": "json"}, headers=UA, timeout=10)
        r.raise_for_status()
        rows = r.json()
        if not rows:
            raise ValueError("no TAF returned for " + icao)
        t = rows[0]
        now = time.time()
        v_from, v_to = t.get("validTimeFrom"), t.get("validTimeTo")
        periods = []
        for f in t.get("fcsts", []):
            chg = f.get("fcstChange")
            t0, t1 = f.get("timeFrom"), f.get("timeTo")
            end = f.get("timeBec") or t1
            same_day = _z(t0, True)[:2] == _z(v_from, True)[:2]
            fmt = (lambda x: _z(x)) if same_day else (lambda x: _z(x, True))
            if chg == "FM":
                label = "FM " + fmt(t0)
            elif chg in ("BECMG", "TEMPO", "PROB"):
                prob = f.get("probability")
                head = chg if chg != "PROB" else "PROB%s" % (prob or "")
                if chg == "TEMPO" and prob:
                    head = "PROB%s TEMPO" % prob
                label = "%s %s-%s" % (head, fmt(t0), _z(end))
            else:
                label = "Initial"
            wd, ws, wg = f.get("wdir"), f.get("wspd"), f.get("wgst")
            if ws is None:
                wind = ""
            elif ws == 0:
                wind = "Calm"
            else:
                wdtxt = "VRB" if wd == "VRB" else "%03d" % int(wd or 0)
                wind = "%s%02d%sKT" % (wdtxt, ws, "G%02d" % wg if wg else "")
            vis_raw = f.get("visib")
            vis = _parse_vis(vis_raw)
            vtxt = "" if vis_raw is None else ("P6SM" if str(vis_raw).endswith("+") else "%sSM" % vis_raw)
            sky = []
            for c in f.get("clouds") or []:
                if c.get("base") is None:
                    sky.append(c.get("cover") or "")
                else:
                    sky.append("%s%03d" % (c.get("cover"), int(c["base"] // 100)))
            if f.get("vertVis") is not None:
                sky.insert(0, "VV%03d" % int(f["vertVis"]))
            periods.append({
                "label": label,
                "kind": chg or "BASE",
                "cat": _flight_cat(vis, f.get("clouds"), f.get("vertVis")),
                "wind": wind,
                "vis": vtxt,
                "sky": " ".join(s for s in sky if s),
                "wx": f.get("wxString") or "",
                "active": bool(t0 and t1 and t0 <= now < t1),
            })
        out = {
            "ok": True,
            "station": t.get("icaoId", icao),
            "name": t.get("name"),
            "issued": _z(int(datetime.fromisoformat(t["issueTime"].replace("Z", "+00:00")).timestamp()), True)
            if t.get("issueTime") else None,
            "valid": "%s - %s" % (_z(v_from, True), _z(v_to, True)) if v_from and v_to else None,
            "raw": t.get("rawTAF"),
            "periods": periods,
        }
        _taf_cache.update(t=time.time(), data=out)
        return out
    except Exception as e:
        if _taf_cache["data"]:
            stale = dict(_taf_cache["data"])
            stale["stale"] = True
            return stale
        return {"ok": False, "error": str(e)}


# ---------------------------------------------------------------- runways
def angle_diff(a, b):
    return (a - b + 180) % 360 - 180


def runway_calc(m):
    """Headwind / crosswind per runway end. METAR winds are TRUE, so the
    config must carry true runway headings (mag heading is for display only)."""
    rwys = CFG["airport"].get("runways", [])
    if not rwys or not m or m.get("ok") is False or m.get("wspd") is None:
        return None
    wdir, wspd, wgst = m.get("wdir"), m["wspd"], m.get("wgst")
    if not wspd:
        return {"state": "calm", "best": None, "ends": []}
    if not isinstance(wdir, (int, float)):
        return {"state": "variable", "wspd": wspd, "best": None, "ends": []}

    def comp(hdg, spd):
        d = math.radians(angle_diff(wdir, hdg))
        return spd * math.cos(d), spd * math.sin(d)  # (headwind, +xw = from right)

    ends, raw = [], []
    for r in rwys:
        hw, xw = comp(r["true_hdg"], wspd)
        e = {"id": r["id"], "mag_hdg": r.get("mag_hdg"), "hw": round(hw),
             "xw": round(abs(xw)), "xw_from": "right" if xw > 0 else "left"}
        if wgst:
            ghw, gxw = comp(r["true_hdg"], wgst)
            e["ghw"], e["gxw"] = round(ghw), round(abs(gxw))
        e["xw_max"] = max(e["xw"], e.get("gxw", 0))  # crosswind including gusts
        ends.append(e)
        raw.append((hw, -e["xw_max"]))  # most headwind, then least crosswind (gusts included)
    best = ends[max(range(len(ends)), key=lambda i: raw[i])]["id"]
    return {"state": "ok", "wdir": wdir, "wspd": wspd, "wgst": wgst, "best": best, "ends": ends}


# --------------------------------------------------------------- aircraft
_src_cache = {}   # source name -> {"t": fetch time, "data": [aircraft], "ok": bool, "err": str|None}
RECEIVER_STATUS = {}


NETWORK_URLS = {  # community feeds with the same readsb-style JSON ({"ac": [...]})
    "airplanes.live": "https://api.airplanes.live/v2/point/{lat}/{lon}/{radius}",
    "adsb.lol": "https://api.adsb.lol/v2/point/{lat}/{lon}/{radius}",
}


def adsb_sources():
    """Configured aircraft sources. Supports the "sources" list (local SDR receivers plus
    internet feeds) and the old single "source"/"local_url" settings."""
    a = CFG["adsb"]
    if a.get("sources"):
        return [s for s in a["sources"] if s.get("enabled", True)]
    if a.get("source") == "local":
        return [{"name": "1090", "kind": "local", "url": a["local_url"]}]
    return [{"name": "net", "kind": "airplanes.live", "center": a["network_center"]}]


def _fetch_source(s):
    kind = s.get("kind", "local")
    if kind == "local":
        r = requests.get(s["url"], timeout=4)
        r.raise_for_status()
        return r.json().get("aircraft", [])
    c = s.get("center") or CFG["adsb"]["network_center"]
    url = NETWORK_URLS[kind].format(lat=c["lat"], lon=c["lon"], radius=min(250, int(c["radius_nm"])))
    r = requests.get(url, headers=UA, timeout=10)
    r.raise_for_status()
    return r.json().get("ac", [])


def fetch_raw_aircraft():
    """Poll every enabled source (each on its own refresh interval), tag each aircraft with
    its source and merge by ICAO hex. A source that is down is reported in RECEIVER_STATUS and
    never blocks the others; a source with "fallback_for" is only used while that source is
    failing. When several sources hear the same aircraft the freshest position wins, but
    earlier sources in the list (the local radios) win ties within PREFER_S seconds."""
    default_ttl = CFG.get("aircraft_refresh_seconds", 4)
    max_age = CFG["adsb"].get("max_position_age_s", 60)
    keep_stale, PREFER_S = 30, 5
    now = time.time()
    merged = {}
    for rank, s in enumerate(adsb_sources()):
        name = s.get("name") or s.get("url") or s.get("kind")
        primary = s.get("fallback_for")
        if primary and RECEIVER_STATUS.get(primary, {}).get("ok", False):
            RECEIVER_STATUS.pop(name, None)  # standby: primary is healthy
            continue
        c = _src_cache.setdefault(name, {"t": 0, "data": [], "ok": False, "err": "not polled yet"})
        if now - c["t"] >= s.get("refresh_seconds", default_ttl):
            try:
                c.update(t=now, data=_fetch_source(s), ok=True, err=None, last_ok=now)
            except Exception as e:
                c.update(t=now, ok=False, err=str(e)[:120])
                if now - c.get("last_ok", 0) > keep_stale:
                    c["data"] = []
        data = c["data"]
        RECEIVER_STATUS[name] = {"name": name, "ok": c["ok"], "count": len(data), "error": c["err"]}
        for ac in data:
            age = ac.get("seen_pos", ac.get("seen"))
            if age is not None and age > max_age:
                continue
            age = age if age is not None else 0
            ac = dict(ac, _src=name, _age=age, _rank=rank)
            key = ac.get("hex") or id(ac)
            cur = merged.get(key)
            if cur is None or (age + (PREFER_S if rank else 0)) < (cur["_age"] + (PREFER_S if cur["_rank"] else 0)):
                merged[key] = ac
    return list(merged.values())


def normalize(ac, apt):
    lat, lon = ac.get("lat"), ac.get("lon")
    if lat is None or lon is None:
        return None
    alt = ac.get("alt_baro")
    if alt == "ground":
        alt = 0
    elif not isinstance(alt, (int, float)):
        alt = None
    callsign = (ac.get("flight") or "").strip()
    prefix = CFG.get("callsign_prefix", "CAP").upper()
    return {
        "hex": ac.get("hex"),
        "callsign": callsign or (ac.get("r") or ac.get("hex") or "?"),
        "reg": ac.get("r"),
        "type": ac.get("t"),
        "lat": lat,
        "lon": lon,
        "alt": alt,
        "gs": None if ac.get("gs") is None else round(ac["gs"]),
        "trk": ac.get("track"),
        "dist": round(haversine_nm(apt["lat"], apt["lon"], lat, lon), 1),
        "brg": round(bearing_deg(apt["lat"], apt["lon"], lat, lon)),
        "is_cap": callsign.upper().startswith(prefix),
        "src": ac.get("_src"),
    }


@app.route("/api/data")
def api_data():
    apt = CFG["airport"]
    box = CFG["map_bbox"]
    area_nm = CFG.get("area_radius_nm", 30)
    items = [n for n in (normalize(a, apt) for a in fetch_raw_aircraft()) if n]

    max_alt = CFG.get("area_max_alt_ft")  # None = no ceiling; unknown altitude is kept
    area = sorted((a for a in items if a["dist"] <= area_nm
                   and (max_alt is None or a["alt"] is None or a["alt"] <= max_alt)),
                  key=lambda a: a["dist"])
    in_box = [a for a in items
              if box["lat_min"] <= a["lat"] <= box["lat_max"]
              and box["lon_min"] <= a["lon"] <= box["lon_max"]]
    cap = [a for a in in_box if a["is_cap"]]
    other = [{"lat": a["lat"], "lon": a["lon"]} for a in in_box if not a["is_cap"]] \
        if CFG.get("show_other_traffic_on_map", True) else []

    metar = get_metar()
    return jsonify({
        "airport": apt,
        "area_radius_nm": area_nm,
        "area_max_alt_ft": max_alt,
        "metar": metar,
        "runways": runway_calc(metar),
        "taf": get_taf(),
        "airport_cats": get_airport_cats(),
        # flash alert: steady wind OR gust above 30 kt
        "high_wind": max((metar or {}).get("wspd") or 0, (metar or {}).get("wgst") or 0) > 30,
        "area": area[:40],
        "cap": cap,
        "other": other,
        "total_tracked": len(items),
        "receivers": list(RECEIVER_STATUS.values()),
        "updated": time.strftime("%H:%M:%S"),
    })


@app.route("/api/config")
def api_config():
    return jsonify({"airport": CFG["airport"], "map_bbox": CFG["map_bbox"],
                    "map_airports": CFG.get("map_airports", []),
                    "callsign_prefix": CFG.get("callsign_prefix", "CAP")})


@app.route("/")
def index():
    return send_from_directory(app.static_folder, "index.html")


if __name__ == "__main__":
    app.run(host=CFG.get("host", "0.0.0.0"), port=CFG.get("port", 5000), threaded=True)
