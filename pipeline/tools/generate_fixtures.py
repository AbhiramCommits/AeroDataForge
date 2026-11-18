#!/usr/bin/env python3
"""Deterministic formatter for the hand-curated AeroDataForge fixtures.

The *content* below (airports, navaids, airways, weather) is curated by hand from
public-domain FAA/NOAA-style data.  This script only guarantees that every record
lands in the documented fixed-width columns, so the committed fixtures are byte
reproducible.  Run from the repository root:

    python3 pipeline/tools/generate_fixtures.py
"""

from __future__ import annotations

import pathlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURES = ROOT / "data" / "fixtures"

EFF = "20261029"
EFF2 = "20261126"

# (faa, icao, name, state, lat_dms, lon_dms, elevation_ft, ownership, ctaf, runways)
AIRPORTS = [
    ("MSP", "KMSP", "MINNEAPOLIS-SAINT PAUL INTL/WOLD-CHAMBERLAIN", "MN", "44-52-59.7000N", "093-13-15.5000W", 841, "PUBLIC", "118.700", 4),
    ("JFK", "KJFK", "JOHN F KENNEDY INTL", "NY", "40-38-23.0000N", "073-46-44.0000W", 13, "PUBLIC", "123.900", 4),
    ("LAX", "KLAX", "LOS ANGELES INTL", "CA", "33-56-33.3000N", "118-24-29.4000W", 128, "PUBLIC", "120.950", 4),
    ("ORD", "KORD", "CHICAGO O'HARE INTL", "IL", "41-58-42.8000N", "087-54-17.2000W", 672, "PUBLIC", "120.750", 8),
    ("ATL", "KATL", "HARTSFIELD-JACKSON ATLANTA INTL", "GA", "33-38-12.7000N", "084-25-36.9000W", 1026, "PUBLIC", "119.100", 5),
    ("DFW", "KDFW", "DALLAS/FORT WORTH INTL", "TX", "32-53-47.6000N", "097-02-24.0000W", 607, "PUBLIC", "118.550", 7),
    ("DEN", "KDEN", "DENVER INTL", "CO", "39-51-42.0000N", "104-40-23.0000W", 5434, "PUBLIC", "120.350", 6),
    ("SFO", "KSFO", "SAN FRANCISCO INTL", "CA", "37-37-07.8000N", "122-22-31.4000W", 13, "PUBLIC", "120.500", 4),
    ("SEA", "KSEA", "SEATTLE-TACOMA INTL", "WA", "47-26-56.3000N", "122-18-33.6000W", 433, "PUBLIC", "119.900", 3),
    ("BOS", "KBOS", "BOSTON LOGAN INTL", "MA", "42-21-46.8000N", "071-00-18.6000W", 20, "PUBLIC", "121.900", 6),
    ("MIA", "KMIA", "MIAMI INTL", "FL", "25-47-43.1000N", "080-17-40.5000W", 8, "PUBLIC", "118.300", 4),
    ("PHX", "KPHX", "PHOENIX SKY HARBOR INTL", "AZ", "33-26-03.6000N", "112-00-26.2000W", 1135, "PUBLIC", "118.700", 3),
    ("LAS", "KLAS", "HARRY REID INTL", "NV", "36-04-48.6000N", "115-09-08.2000W", 2181, "PUBLIC", "119.900", 4),
    ("MCO", "KMCO", "ORLANDO INTL", "FL", "28-25-45.9000N", "081-18-32.4000W", 96, "PUBLIC", "118.450", 4),
    ("EWR", "KEWR", "NEWARK LIBERTY INTL", "NJ", "40-41-32.9000N", "074-10-07.2000W", 18, "PUBLIC", "118.300", 3),
    ("IAH", "KIAH", "GEORGE BUSH INTERCONTINENTAL/HOUSTON", "TX", "29-59-04.0000N", "095-20-29.0000W", 97, "PUBLIC", "120.750", 5),
    ("CLT", "KCLT", "CHARLOTTE/DOUGLAS INTL", "NC", "35-12-50.4000N", "080-56-35.4000W", 748, "PUBLIC", "118.100", 4),
    ("DTW", "KDTW", "DETROIT METROPOLITAN WAYNE COUNTY", "MI", "42-12-44.8000N", "083-21-12.9000W", 645, "PUBLIC", "118.850", 6),
    ("PHL", "KPHL", "PHILADELPHIA INTL", "PA", "39-52-19.2000N", "075-14-27.5000W", 36, "PUBLIC", "119.750", 4),
    ("LGA", "KLGA", "LA GUARDIA", "NY", "40-46-38.1000N", "073-52-21.4000W", 21, "PUBLIC", "118.700", 3),
    ("BWI", "KBWI", "BALTIMORE/WASHINGTON INTL THURGOOD MARSHAL", "MD", "39-10-31.3000N", "076-40-06.1000W", 146, "PUBLIC", "119.400", 3),
    ("SLC", "KSLC", "SALT LAKE CITY INTL", "UT", "40-47-18.0000N", "111-58-39.0000W", 4227, "PUBLIC", "119.100", 4),
    ("SAN", "KSAN", "SAN DIEGO INTL", "CA", "32-44-01.0000N", "117-11-23.0000W", 17, "PUBLIC", "118.300", 1),
    ("IAD", "KIAD", "WASHINGTON DULLES INTL", "VA", "38-56-40.0000N", "077-27-41.0000W", 313, "PUBLIC", "120.100", 4),
    ("DCA", "KDCA", "RONALD REAGAN WASHINGTON NATIONAL", "VA", "38-51-07.6000N", "077-02-15.7000W", 15, "PUBLIC", "119.100", 3),
    ("MDW", "KMDW", "CHICAGO MIDWAY INTL", "IL", "41-47-09.6000N", "087-45-08.9000W", 620, "PUBLIC", "121.700", 5),
    ("TPA", "KTPA", "TAMPA INTL", "FL", "27-58-31.9000N", "082-32-00.4000W", 26, "PUBLIC", "119.500", 3),
    ("PDX", "KPDX", "PORTLAND INTL", "OR", "45-35-19.3000N", "122-36-01.5000W", 31, "PUBLIC", "118.700", 3),
    ("HNL", "PHNL", "DANIEL K INOUYE INTL", "HI", "21-19-07.0000N", "157-55-20.0000W", 13, "PUBLIC", "118.300", 4),
    ("ANC", "PANC", "TED STEVENS ANCHORAGE INTL", "AK", "61-10-27.0000N", "149-59-47.0000W", 152, "PUBLIC", "118.300", 3),
    ("AUS", "KAUS", "AUSTIN-BERGSTROM INTL", "TX", "30-11-40.0000N", "097-40-12.0000W", 542, "PUBLIC", "121.900", 3),
    ("BNA", "KBNA", "NASHVILLE INTL", "TN", "36-07-28.0000N", "086-40-41.0000W", 599, "PUBLIC", "118.600", 4),
    ("STL", "KSTL", "ST LOUIS LAMBERT INTL", "MO", "38-44-51.0000N", "090-21-36.0000W", 618, "PUBLIC", "118.500", 4),
    ("RDU", "KRDU", "RALEIGH-DURHAM INTL", "NC", "35-52-39.0000N", "078-47-14.0000W", 435, "PUBLIC", "120.300", 3),
    ("SMF", "KSMF", "SACRAMENTO INTL", "CA", "38-41-43.0000N", "121-35-26.0000W", 27, "PUBLIC", "118.100", 2),
    ("SJC", "KSJC", "NORMAN Y MINETA SAN JOSE INTL", "CA", "37-21-46.0000N", "121-55-44.0000W", 62, "PUBLIC", "118.300", 2),
    ("OAK", "KOAK", "METROPOLITAN OAKLAND INTL", "CA", "37-43-17.0000N", "122-13-15.0000W", 9, "PUBLIC", "118.300", 4),
    ("CLE", "KCLE", "CLEVELAND-HOPKINS INTL", "OH", "41-24-42.0000N", "081-50-59.0000W", 791, "PUBLIC", "120.900", 3),
    ("PIT", "KPIT", "PITTSBURGH INTL", "PA", "40-29-30.0000N", "080-13-58.0000W", 1203, "PUBLIC", "118.300", 4),
    ("CVG", "KCVG", "CINCINNATI/NORTHERN KENTUCKY INTL", "KY", "39-02-56.0000N", "084-40-04.0000W", 896, "PUBLIC", "118.300", 4),
]

# (ident, type, lat, lon, freq_khz, mag_var, state, name)
NAVAIDS = [
    ("MSP", "VORTAC", "44-54-06.0000N", "093-13-56.0000W", 115300, "003.0E", "MN", "MINNEAPOLIS"),
    ("GEP", "VORTAC", "45-08-42.0000N", "093-22-25.0000W", 117300, "004.0E", "MN", "GOPHER"),
    ("FCM", "DME", "44-49-55.0000N", "093-27-19.0000W", 110600, "004.0E", "MN", "FLYING CLOUD"),
    ("JFK", "VORTAC", "40-37-58.0000N", "073-46-16.0000W", 115900, "013.0W", "NY", "KENNEDY"),
    ("LAX", "VORTAC", "33-55-30.0000N", "118-25-54.0000W", 113600, "012.0E", "CA", "LOS ANGELES"),
    ("ORD", "VORTAC", "41-59-15.0000N", "087-54-14.0000W", 113900, "003.0W", "IL", "CHICAGO O'HARE"),
    ("ATL", "VORTAC", "33-37-45.0000N", "084-26-07.0000W", 116900, "005.0W", "GA", "ATLANTA"),
    ("DFW", "VORTAC", "32-52-42.0000N", "097-02-27.0000W", 117000, "006.0E", "TX", "DALLAS-FORT WORTH"),
    ("DEN", "VORTAC", "40-01-05.0000N", "104-40-00.0000W", 114100, "009.0E", "CO", "DENVER"),
    ("SFO", "VORTAC", "37-37-08.0000N", "122-22-31.0000W", 115800, "013.0E", "CA", "SAN FRANCISCO"),
    ("SEA", "VORTAC", "47-26-56.0000N", "122-18-34.0000W", 116800, "016.0E", "WA", "SEATTLE"),
    ("BOS", "VORTAC", "42-21-27.0000N", "070-59-22.0000W", 117400, "015.0W", "MA", "BOSTON"),
    ("MIA", "VORTAC", "25-47-56.0000N", "080-17-02.0000W", 116400, "007.0W", "FL", "MIAMI"),
    ("PHX", "VORTAC", "33-24-33.0000N", "111-58-16.0000W", 115600, "010.0E", "AZ", "PHOENIX"),
    ("LAS", "VORTAC", "36-04-41.0000N", "115-09-36.0000W", 116700, "011.0E", "NV", "LAS VEGAS"),
    ("MCO", "VORTAC", "28-27-56.0000N", "081-20-22.0000W", 114200, "006.0W", "FL", "ORLANDO"),
    ("EWR", "VORTAC", "40-43-26.0000N", "074-05-56.0000W", 115700, "012.0W", "NJ", "NEWARK"),
    ("IAH", "VORTAC", "29-57-25.0000N", "095-20-39.0000W", 114100, "006.0E", "TX", "HUMBLE"),
    ("CLT", "VORTAC", "35-11-25.0000N", "080-57-06.0000W", 115000, "007.0W", "NC", "CHARLOTTE"),
    ("DTW", "VORTAC", "42-10-20.0000N", "083-21-26.0000W", 115700, "006.0W", "MI", "DETROIT"),
    ("PHL", "VORTAC", "39-56-59.0000N", "075-18-24.0000W", 114900, "011.0W", "PA", "PHILADELPHIA"),
    ("SLC", "VORTAC", "40-51-08.0000N", "111-59-59.0000W", 116200, "011.0E", "UT", "SALT LAKE CITY"),
    ("DCA", "VOR", "38-58-19.0000N", "077-02-42.0000W", 111000, "010.0W", "VA", "WASHINGTON"),
    ("ADW", "NDB", "38-48-32.0000N", "076-52-01.0000W", 270, "011.0W", "MD", "ANDREWS"),
    ("NKX", "TACAN", "32-55-05.0000N", "117-07-24.0000W", 113500, "011.0E", "CA", "MIRAMAR"),
]

# designator, type, [fix ident, lat, lon]
AIRWAYS = [
    ("V2", "VICTOR", [("MSP", "44-54-06.0000N", "093-13-56.0000W"), ("GEP", "45-08-42.0000N", "093-22-25.0000W"), ("ORD", "41-59-15.0000N", "087-54-14.0000W"), ("DTW", "42-10-20.0000N", "083-21-26.0000W")]),
    ("V4", "VICTOR", [("DEN", "40-01-05.0000N", "104-40-00.0000W"), ("SLC", "40-51-08.0000N", "111-59-59.0000W"), ("SEA", "47-26-56.0000N", "122-18-34.0000W")]),
    ("V6", "VICTOR", [("LAX", "33-55-30.0000N", "118-25-54.0000W"), ("PHX", "33-24-33.0000N", "111-58-16.0000W"), ("ABQ", "35-02-38.0000N", "106-36-59.0000W"), ("DFW", "32-52-42.0000N", "097-02-27.0000W")]),
    ("V8", "VICTOR", [("SFO", "37-37-08.0000N", "122-22-31.0000W"), ("OAK", "37-43-17.0000N", "122-13-15.0000W"), ("SJC", "37-21-46.0000N", "121-55-44.0000W"), ("SMF", "38-41-43.0000N", "121-35-26.0000W")]),
    ("V25", "VICTOR", [("ATL", "33-37-45.0000N", "084-26-07.0000W"), ("CLT", "35-11-25.0000N", "080-57-06.0000W"), ("RDU", "35-52-39.0000N", "078-47-14.0000W"), ("DCA", "38-58-19.0000N", "077-02-42.0000W")]),
    ("V26", "VICTOR", [("MIA", "25-47-56.0000N", "080-17-02.0000W"), ("MCO", "28-27-56.0000N", "081-20-22.0000W"), ("JAX", "30-29-38.0000N", "081-41-16.0000W"), ("ATL", "33-37-45.0000N", "084-26-07.0000W")]),
    ("V123", "VICTOR", [("MSP", "44-54-06.0000N", "093-13-56.0000W"), ("FCM", "44-49-55.0000N", "093-27-19.0000W"), ("OMA", "41-16-02.0000N", "095-52-02.0000W"), ("DEN", "40-01-05.0000N", "104-40-00.0000W")]),
    ("V268", "VICTOR", [("BOS", "42-21-27.0000N", "070-59-22.0000W"), ("JFK", "40-37-58.0000N", "073-46-16.0000W"), ("PHL", "39-56-59.0000N", "075-18-24.0000W"), ("DCA", "38-58-19.0000N", "077-02-42.0000W")]),
    ("J6", "JET", [("DFW", "32-52-42.0000N", "097-02-27.0000W"), ("MEM", "35-04-02.0000N", "089-58-55.0000W"), ("ATL", "33-37-45.0000N", "084-26-07.0000W"), ("DCA", "38-58-19.0000N", "077-02-42.0000W")]),
    ("J89", "JET", [("SFO", "37-37-08.0000N", "122-22-31.0000W"), ("SLC", "40-51-08.0000N", "111-59-59.0000W"), ("DEN", "40-01-05.0000N", "104-40-00.0000W"), ("ORD", "41-59-15.0000N", "087-54-14.0000W")]),
    ("J146", "JET", [("LAX", "33-55-30.0000N", "118-25-54.0000W"), ("LAS", "36-04-41.0000N", "115-09-36.0000W"), ("DEN", "40-01-05.0000N", "104-40-00.0000W"), ("MSP", "44-54-06.0000N", "093-13-56.0000W")]),
    ("Q76", "RNAV", [("SEA", "47-26-56.0000N", "122-18-34.0000W"), ("GEG", "47-34-12.0000N", "117-37-34.0000W"), ("MSO", "46-54-36.0000N", "114-05-05.0000W"), ("SLC", "40-51-08.0000N", "111-59-59.0000W")]),
    ("Q106", "RNAV", [("MIA", "25-47-56.0000N", "080-17-02.0000W"), ("ATL", "33-37-45.0000N", "084-26-07.0000W"), ("BNA", "36-07-28.0000N", "086-40-41.0000W"), ("ORD", "41-59-15.0000N", "087-54-14.0000W")]),
    ("T215", "RNAV", [("PHX", "33-24-33.0000N", "111-58-16.0000W"), ("LAS", "36-04-41.0000N", "115-09-36.0000W"), ("RNO", "39-30-57.0000N", "119-46-12.0000W"), ("PDX", "45-35-19.0000N", "122-36-01.5000W")]),
    ("T227", "RNAV", [("DEN", "40-01-05.0000N", "104-40-00.0000W"), ("ABQ", "35-02-38.0000N", "106-36-59.0000W"), ("PHX", "33-24-33.0000N", "111-58-16.0000W"), ("LAX", "33-55-30.0000N", "118-25-54.0000W")]),
]

METAR_C1 = [
    "KMSP 291853Z 31012G18KT 10SM FEW250 08/02 A3005 RMK AO2 SLP120 T00830017",
    "KJFK 291851Z 27014KT 10SM FEW050 SCT250 18/09 A2992 RMK AO2 SLP132",
    "KLAX 291853Z 25008KT 6SM HZ FEW015 SCT200 21/14 A2995 RMK AO2",
    "KORD 291851Z 24012KT 10SM BKN045 18/09 A2998 RMK AO2",
    "KATL 291852Z 30009KT 10SM SCT060 24/12 A3008",
    "KDFW 291853Z 18011KT 10SM FEW250 27/15 A2996",
    "KDEN 291853Z 02008KT 10SM SCT120 22/M05 A3012 RMK AO2 SLP123",
    "KSFO 291856Z 28012KT 10SM FEW008 SCT200 17/12 A3002",
    "KSEA 291853Z 18006KT CAVOK 12/08 A3012",
    "KBOS 291854Z 24008KT 10SM FEW045 15/07 A3001",
    "KMIA 291853Z 09012KT 10SM SCT025 BKN060 28/23 A2994",
    "KPHX 291851Z 00000KT 10SM CLR 31/06 A2988",
    "KLAS 291856Z VRB04KT 10SM CLR 30/04 A2985",
    "KMCO 291853Z 07010KT 10SM SCT030 27/21 A2996",
    "KEWR 291851Z 28013G20KT 10SM FEW055 17/08 A2993",
    "KIAH 291853Z 12008KT 10SM SCT040 26/19 A2991",
    "KCLT 291852Z 22007KT 10SM FEW070 23/11 A3004",
    "KDTW 291853Z 26011KT 10SM BKN060 16/07 A2999",
    "KPHL 291854Z 27010KT 10SM FEW050 18/08 A2994",
    "KLGA 291851Z 29012KT 10SM SCT250 18/09 A2992",
    "KBWI 291854Z 27008KT 10SM FEW060 19/08 A2996",
    "KSLC 291854Z 15006KT 10SM FEW120 20/M02 A3010",
    "KSAN 291851Z 27009KT 7SM FEW012 22/16 A2997",
    "KIAD 291852Z 29009KT 10SM SCT055 19/07 A2995",
    "KDCA 291852Z 28008KT 10SM FEW060 20/08 A2993",
    "KMDW 291853Z 25013KT 10SM BKN050 17/08 A2998",
    "KTPA 291853Z 06009KT 10SM SCT035 28/22 A2995",
    "KPDX 291853Z 31005KT 10SM FEW040 14/07 A3015",
    "PHNL 291853Z 07012KT 10SM FEW025 28/21 A3001",
    "PANC 291853Z 00000KT 10SM FEW035 01/M03 A2997",
    "KAUS 291853Z 17010KT 10SM SCT045 28/17 A2992",
    "KBNA 291853Z 21007KT 10SM FEW055 22/12 A3002",
    "KSTL 291851Z 25010KT 10SM BKN065 19/09 A2997",
    "KRDU 291851Z 23006KT 10SM FEW070 22/10 A3005",
    "KSMF 291853Z 33007KT 10SM CLR 23/08 A2999",
    "KSJC 291853Z 32008KT 10SM FEW020 21/12 A3000",
    "KOAK 291853Z 28011KT 10SM FEW010 18/13 A3001",
    "KCLE 291851Z 26009KT 10SM OVC055 15/08 A2996",
    "KPIT 291851Z 27008KT 10SM BKN060 16/07 A2998",
    "KCVG 291852Z 25010KT 10SM SCT060 18/08 A2999",
    "KBIL 291853Z 24012KT 10SM FEW100 16/M01 A3003",
    "KBOI 291853Z 33006KT 10SM CLR 18/02 A3006",
    "KABQ 291852Z 00000KT 10SM FEW120 24/M07 A2991",
    "KOKC 291852Z 19013G21KT 10SM SCT250 26/14 A2990",
    "KOMA 291852Z 20009KT 10SM BKN050 21/11 A2994",
    "KDSM 291853Z 21010KT 10SM SCT055 20/10 A2995",
    "KMKE 291852Z 26011KT 10SM BKN055 15/07 A2998",
    "KGRR 291853Z 25009KT 10SM OVC050 14/07 A2997",
    "KIND 291854Z 24008KT 10SM SCT065 18/09 A2999",
    "KCMH 291851Z 26007KT 10SM BKN070 17/08 A2998",
    "KMEM 291854Z 19009KT 10SM SCT250 25/14 A2991",
    "KMSY 291853Z 09012KT 1/2SM FG VV002 21/20 A2990 RMK AO2",
    "KSAT 291851Z 16011KT 10SM FEW045 28/18 A2992",
    "KELP 291851Z 26010KT 10SM CLR 24/03 A2985 RMK AO2",
]

# Cycle 2: remove KELP, add KFAT/KRNO/KPSP, change four, plus two malformed.
METAR_C2 = [m for m in METAR_C1 if not m.startswith("KELP ")]
METAR_C2 = [m.replace("2918", "2618", 1) for m in METAR_C2]
METAR_C2 = [
    "KMSP 261853Z 32015G22KT 10SM FEW250 07/01 A3001 RMK AO2 SLP118" if m.startswith("KMSP ") else
    "KORD 261851Z 25014KT 10SM BKN040 20/10 A2996 RMK AO2" if m.startswith("KORD ") else
    "KMIA 261853Z 10010KT 10SM SCT030 BKN055 29/24 A2992" if m.startswith("KMIA ") else
    "KSFO 261856Z 27010KT 10SM FEW010 SCT200 16/11 A3003" if m.startswith("KSFO ") else m
    for m in METAR_C2
]
METAR_C2 += [
    "KFAT 261853Z 31006KT 10SM CLR 22/09 A3001",
    "KRNO 261855Z 04005KT 10SM FEW100 18/01 A3004",
    "KPSP 261853Z VRB03KT 10SM CLR 30/08 A2989",
    # Deliberately malformed: gust 320 kt exceeds the 250 kt rule.
    "KJFK 261851Z 27015G320KT 10SM FEW250 18/09 A2992",
    # Deliberately malformed: altimeter 34.56 inHg exceeds the 32.00 inHg rule.
    "KORD 261851Z 24012KT 10SM BKN045 18/09 A3456",
]

TAF_C1 = [
    "KJFK 291720Z 2918/3024 27014G22KT P6SM FEW050 SCT250 FM292300 29010KT P6SM SKC FM300600 31008KT P6SM SCT250",
    "KLAX 291720Z 2918/3024 25010KT P6SM FEW015 SCT200 FM300300 26008KT P6SM SKC",
    "KORD 291720Z 2918/3024 24012KT P6SM BKN045 FM292200 25010KT P6SM SCT050 FM300400 27008KT P6SM SKC",
    "KATL 291720Z 2918/3024 30009KT P6SM SCT060 FM300000 32006KT P6SM SKC",
    "KDFW 291720Z 2918/3024 18011KT P6SM FEW250 FM300000 17008KT P6SM SCT250",
    "KDEN 291720Z 2918/3024 02008KT P6SM SCT120 FM292100 36010KT P6SM SCT100",
    "KSFO 291720Z 2918/3024 28012KT P6SM FEW008 SCT200 FM300500 29008KT P6SM SKC",
    "KSEA 291720Z 2918/3024 18006KT P6SM SCT050 FM300800 20005KT P6SM BKN025",
    "KBOS 291720Z 2918/3024 24008KT P6SM FEW045 FM300200 25010KT P6SM SKC",
    "KMIA 291720Z 2918/3024 09012KT P6SM SCT025 BKN060 TEMPO 2920/2924 4SM SHRA BKN020",
    "KPHX 291720Z 2918/3024 00000KT P6SM CLR FM292000 24006KT P6SM SKC",
    "KMSP 291720Z 2918/3024 31012G18KT P6SM FEW250 FM292300 32010KT P6SM SCT250",
]

TAF_C2 = [t for t in TAF_C1 if not t.startswith("KPHX ")]
TAF_C2 = [t.replace("291720Z 2918/3024", "261720Z 2618/2724", 1).replace("FM292300", "FM262300")
          .replace("FM300600", "FM270600").replace("FM292200", "FM262200").replace("FM300400", "FM270400")
          .replace("FM300000", "FM270000").replace("FM292100", "FM262100").replace("FM300500", "FM270500")
          .replace("FM300800", "FM270800").replace("FM300200", "FM270200").replace("TEMPO 2920/2924", "TEMPO 2620/2624")
          .replace("FM300300", "FM270300") for t in TAF_C2]
TAF_C2 = [
    "KJFK 261720Z 2618/2724 28018G26KT P6SM FEW050 SCT250 FM262300 29012KT P6SM SKC FM270600 31008KT P6SM SCT250" if t.startswith("KJFK ") else
    "KORD 261720Z 2618/2724 25014KT P6SM BKN040 TEMPO 2620/2624 5SM SHRA BKN025 FM270400 27008KT P6SM SKC" if t.startswith("KORD ") else
    "KMIA 261720Z 2618/2724 10010KT P6SM SCT030 BKN055 BECMG 2622/2624 09012KT P6SM SCT030" if t.startswith("KMIA ") else t
    for t in TAF_C2
]
TAF_C2 += [
    "KTPA 261720Z 2618/2724 06009KT P6SM SCT035",
    # Deliberately malformed: valid-from hour 25 does not exist.
    "KSEA 261720Z 2625/2724 20008KT P6SM SCT050",
]


def fit(value, width, align="left"):
    text = str(value)
    if len(text) > width:
        raise ValueError(f"{text!r} exceeds fixed width {width}")
    return text.ljust(width) if align == "left" else text.rjust(width)


def apt_line(row):
    faa, icao, name, state, lat, lon, elev, own, ctaf, rwy = row
    line = (
        fit("APT", 3) + fit(faa, 4) + fit(icao, 4) + fit(name, 52) + fit(state, 2)
        + fit(lat, 14) + fit(lon, 15) + fit(elev, 7, "right") + fit(own, 16)
        + fit(ctaf, 7, "right") + fit(rwy, 3, "right") + fit(EFF, 8)
    )
    assert len(line) == 135, len(line)
    return line


def nav_line(row):
    ident, ntype, lat, lon, freq, mag, state, name = row
    line = (
        fit("NAV", 3) + fit(ident, 4) + fit(ntype, 6) + fit(lat, 14) + fit(lon, 15)
        + fit(freq, 8, "right") + fit(mag, 7) + fit(state, 4) + fit(name, 29)
    )
    assert len(line) == 90, len(line)
    return line


def awy_lines(designator, awy_type, fixes):
    header = fit("AWY", 3) + fit(designator, 5) + fit(awy_type, 6) + fit(len(fixes), 3, "right") + fit(EFF, 8)
    assert len(header) == 25, len(header)
    rows = [header]
    for seq, (ident, lat, lon) in enumerate(fixes, start=1):
        line = fit("FIX", 3) + fit(designator, 5) + fit(seq, 3, "right") + fit(ident, 6) + fit(lat, 14) + fit(lon, 15)
        assert len(line) == 46, len(line)
        rows.append(line)
    return rows


AIRSPACES = """{
  "type": "FeatureCollection",
  "name": "aerodata_sample_airspaces",
  "features": [
    {
      "type": "Feature",
      "properties": {"id": "MSP-C", "name": "Minneapolis Class C (sample)", "class": "C", "floor_ft": 0, "ceiling_ft": 4000},
      "geometry": {"type": "Polygon", "coordinates": [[[-93.45,44.75],[-93.05,44.75],[-93.05,45.02],[-93.45,45.02],[-93.45,44.75]]]}
    },
    {
      "type": "Feature",
      "properties": {"id": "JFK-B", "name": "New York Class B (sample)", "class": "B", "floor_ft": 0, "ceiling_ft": 7000},
      "geometry": {"type": "Polygon", "coordinates": [[[-74.15,40.45],[-73.55,40.45],[-73.55,40.90],[-74.15,40.90],[-74.15,40.45]]]}
    },
    {
      "type": "Feature",
      "properties": {"id": "DEN-B", "name": "Denver Class B (sample)", "class": "B", "floor_ft": 0, "ceiling_ft": 10000},
      "geometry": {"type": "Polygon", "coordinates": [[[-105.05,39.60],[-104.35,39.60],[-104.35,40.10],[-105.05,40.10],[-105.05,39.60]]]}
    },
    {
      "type": "Feature",
      "properties": {"id": "DATELINE-TEST", "name": "Antimeridian test box (sample)", "class": "T", "floor_ft": 0, "ceiling_ft": 2000},
      "geometry": {"type": "Polygon", "coordinates": [[[179.5,-1.0],[-179.5,-1.0],[-179.5,1.0],[179.5,1.0],[179.5,-1.0]]]}
    }
  ]
}
"""


def write(path, lines):
    pathlib.Path(path).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {path} ({len(lines)} lines)")


def main():
    FIXTURES.mkdir(parents=True, exist_ok=True)
    write(FIXTURES / "nasr_apt.txt", [apt_line(r) for r in AIRPORTS])
    write(FIXTURES / "nasr_nav.txt", [nav_line(r) for r in NAVAIDS])
    awy = []
    for d, t, fixes in AIRWAYS:
        awy.extend(awy_lines(d, t, fixes))
    write(FIXTURES / "nasr_awy.txt", awy)
    write(FIXTURES / "metar_cycle1.txt", METAR_C1)
    write(FIXTURES / "taf_cycle1.txt", TAF_C1)
    write(FIXTURES / "metar_cycle2.txt", METAR_C2)
    write(FIXTURES / "taf_cycle2.txt", TAF_C2)
    (FIXTURES / "airspaces.geojson").write_text(AIRSPACES, encoding="utf-8")
    print(f"wrote {FIXTURES / 'airspaces.geojson'}")
    print(f"airports={len(AIRPORTS)} navaids={len(NAVAIDS)} airways={len(AIRWAYS)} "
          f"metar1={len(METAR_C1)} taf1={len(TAF_C1)} metar2={len(METAR_C2)} taf2={len(TAF_C2)}")


if __name__ == "__main__":
    main()
