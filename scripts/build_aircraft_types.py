#!/usr/bin/env python3
"""Build the aircraft type name table from tar1090-db's ICAO type list.

Every ICAO type designator ("B39M") gets a card name ("Boeing 737 MAX 9"):
the hand-written one below for common types, else tar1090-db's ICAO name
tidied up ("BOEING 737 MAX 9" -> "Boeing 737 MAX 9"). Common types also get a
short tag name ("737 MAX 9"); the rest keep the designator on tags.

    python3 scripts/build_aircraft_types.py [path/to/icao_aircraft_types2.js]

Without a path the file is downloaded from GitHub. It is gzip-compressed JSON
despite the .js name.
"""

from __future__ import annotations

import gzip
import json
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT_H = ROOT / "include" / "data" / "aircraft_types.h"
OUT_CPP = ROOT / "src" / "data" / "aircraft_types_data.cpp"

TYPES_URL = (
    "https://raw.githubusercontent.com/wiedehopf/tar1090-db/master/db/"
    "icao_aircraft_types2.js"
)

SHORT_MAX = 10   # tag line
NAME_MAX = 20    # flight card line

# designator: (tag name, card name)
CURATED: dict[str, tuple[str, str]] = {
    # Boeing
    "B712": ("717", "Boeing 717"),
    "B733": ("737-300", "Boeing 737-300"),
    "B734": ("737-400", "Boeing 737-400"),
    "B735": ("737-500", "Boeing 737-500"),
    "B736": ("737-600", "Boeing 737-600"),
    "B737": ("737-700", "Boeing 737-700"),
    "B738": ("737-800", "Boeing 737-800"),
    "B739": ("737-900", "Boeing 737-900"),
    "B37M": ("737 MAX 7", "Boeing 737 MAX 7"),
    "B38M": ("737 MAX 8", "Boeing 737 MAX 8"),
    "B39M": ("737 MAX 9", "Boeing 737 MAX 9"),
    "B3XM": ("737 MAX10", "Boeing 737 MAX 10"),
    "B752": ("757-200", "Boeing 757-200"),
    "B753": ("757-300", "Boeing 757-300"),
    "B762": ("767-200", "Boeing 767-200"),
    "B763": ("767-300", "Boeing 767-300"),
    "B764": ("767-400", "Boeing 767-400"),
    "B772": ("777-200", "Boeing 777-200"),
    "B77L": ("777-200LR", "Boeing 777-200LR"),
    "B773": ("777-300", "Boeing 777-300"),
    "B77W": ("777-300ER", "Boeing 777-300ER"),
    "B788": ("787-8", "Boeing 787-8"),
    "B789": ("787-9", "Boeing 787-9"),
    "B78X": ("787-10", "Boeing 787-10"),
    "B744": ("747-400", "Boeing 747-400"),
    "B748": ("747-8", "Boeing 747-8"),
    # Airbus
    "A318": ("A318", "Airbus A318"),
    "A319": ("A319", "Airbus A319"),
    "A320": ("A320", "Airbus A320"),
    "A321": ("A321", "Airbus A321"),
    "A19N": ("A319neo", "Airbus A319neo"),
    "A20N": ("A320neo", "Airbus A320neo"),
    "A21N": ("A321neo", "Airbus A321neo"),
    "BCS1": ("A220-100", "Airbus A220-100"),
    "BCS3": ("A220-300", "Airbus A220-300"),
    "A306": ("A300", "Airbus A300"),
    "A332": ("A330-200", "Airbus A330-200"),
    "A333": ("A330-300", "Airbus A330-300"),
    "A338": ("A330-800", "Airbus A330-800"),
    "A339": ("A330-900", "Airbus A330-900"),
    "A343": ("A340-300", "Airbus A340-300"),
    "A346": ("A340-600", "Airbus A340-600"),
    "A359": ("A350-900", "Airbus A350-900"),
    "A35K": ("A350-1000", "Airbus A350-1000"),
    "A388": ("A380", "Airbus A380"),
    # Regional jets and turboprops
    "E170": ("E170", "Embraer 170"),
    "E75L": ("E175", "Embraer 175"),
    "E75S": ("E175", "Embraer 175"),
    "E190": ("E190", "Embraer 190"),
    "E195": ("E195", "Embraer 195"),
    "E290": ("E190-E2", "Embraer 190-E2"),
    "E295": ("E195-E2", "Embraer 195-E2"),
    "E135": ("ERJ-135", "Embraer ERJ-135"),
    "E145": ("ERJ-145", "Embraer ERJ-145"),
    "E45X": ("ERJ-145XR", "Embraer ERJ-145XR"),
    "CRJ2": ("CRJ200", "Bombardier CRJ200"),
    "CRJ7": ("CRJ700", "Bombardier CRJ700"),
    "CRJ9": ("CRJ900", "Bombardier CRJ900"),
    "CRJX": ("CRJ1000", "Bombardier CRJ1000"),
    "DH8A": ("Dash 8", "Dash 8-100"),
    "DH8B": ("Dash 8", "Dash 8-200"),
    "DH8C": ("Dash 8", "Dash 8-300"),
    "DH8D": ("Dash 8", "Dash 8-400 (Q400)"),
    "AT43": ("ATR 42", "ATR 42-300"),
    "AT45": ("ATR 42", "ATR 42-500"),
    "AT46": ("ATR 42", "ATR 42-600"),
    "AT72": ("ATR 72", "ATR 72"),
    "AT75": ("ATR 72", "ATR 72-500"),
    "AT76": ("ATR 72", "ATR 72-600"),
    "SF34": ("Saab 340", "Saab 340"),
    "MD11": ("MD-11", "McDonnell MD-11"),
    "MD88": ("MD-88", "MD-88"),
    "MD90": ("MD-90", "MD-90"),
    "DC10": ("DC-10", "DC-10"),
    # Business jets
    "C510": ("Citation", "Citation Mustang"),
    "C525": ("Citation", "Citation CJ1"),
    "C25A": ("Citation", "Citation CJ2"),
    "C25B": ("Citation", "Citation CJ3"),
    "C25C": ("Citation", "Citation CJ4"),
    "C550": ("Citation", "Citation II/Bravo"),
    "C560": ("Citation", "Citation V/Ultra"),
    "C56X": ("Citation", "Citation Excel/XLS"),
    "C650": ("Citation", "Citation III"),
    "C680": ("Citation", "Citation Sovereign"),
    "C68A": ("Citation", "Citation Latitude"),
    "C700": ("Citation", "Citation Longitude"),
    "C750": ("Citation X", "Citation X"),
    "E50P": ("Phenom 100", "Embraer Phenom 100"),
    "E55P": ("Phenom 300", "Embraer Phenom 300"),
    "E545": ("Praetor", "Embraer Praetor 500"),
    "E550": ("Praetor", "Embraer Praetor 600"),
    "E35L": ("Legacy 600", "Embraer Legacy 600"),
    "BE40": ("Hawker 400", "Beechjet/Hawker 400"),
    "PRM1": ("Premier", "Beech Premier I"),
    "H25B": ("Hawker 800", "Hawker 750/800/850"),
    "H25C": ("Hawker", "Hawker 1000"),
    "HA4T": ("Hawker", "Hawker 4000"),
    "CL30": ("Challenger", "Challenger 300"),
    "CL35": ("Challenger", "Challenger 350"),
    "CL60": ("Challenger", "Challenger 600/650"),
    "GL5T": ("Global", "Global 5000/5500"),
    "GLEX": ("Global", "Global 6000/6500"),
    "GL7T": ("Global", "Global 7500"),
    "G280": ("G280", "Gulfstream G280"),
    "GALX": ("G200", "Gulfstream G200"),
    "GLF4": ("Gulfstream", "Gulfstream G-IV"),
    "GLF5": ("Gulfstream", "Gulfstream G-V/G550"),
    "GLF6": ("G650", "Gulfstream G650"),
    "GA5C": ("G500", "Gulfstream G500"),
    "GA6C": ("G600", "Gulfstream G600"),
    "GA7C": ("G700", "Gulfstream G700"),
    "FA50": ("Falcon 50", "Dassault Falcon 50"),
    "F900": ("Falcon 900", "Dassault Falcon 900"),
    "F2TH": ("Falcon2000", "Dassault Falcon 2000"),
    "FA7X": ("Falcon 7X", "Dassault Falcon 7X"),
    "FA8X": ("Falcon 8X", "Dassault Falcon 8X"),
    "LJ35": ("Learjet", "Learjet 35"),
    "LJ40": ("Learjet", "Learjet 40"),
    "LJ45": ("Learjet", "Learjet 45"),
    "LJ60": ("Learjet", "Learjet 60"),
    "LJ75": ("Learjet", "Learjet 75"),
    "HDJT": ("HondaJet", "HondaJet"),
    "PC24": ("PC-24", "Pilatus PC-24"),
    "SF50": ("Vision Jet", "Cirrus Vision Jet"),
    "EA50": ("Eclipse", "Eclipse 500"),
    # Turboprops (business / utility)
    "PC12": ("PC-12", "Pilatus PC-12"),
    "TBM7": ("TBM", "Daher TBM 700"),
    "TBM8": ("TBM", "Daher TBM 850"),
    "TBM9": ("TBM", "Daher TBM 900"),
    "BE9L": ("King Air", "King Air 90"),
    "BE20": ("King Air", "King Air 200"),
    "B350": ("King Air", "King Air 350"),
    "C208": ("Caravan", "Cessna Caravan"),
    "P46T": ("Meridian", "Piper Meridian"),
    # Piston singles and twins
    "C150": ("Cessna 150", "Cessna 150"),
    "C152": ("Cessna 152", "Cessna 152"),
    "C172": ("Cessna 172", "Cessna 172 Skyhawk"),
    "C177": ("Cardinal", "Cessna 177 Cardinal"),
    "C182": ("Cessna 182", "Cessna 182 Skylane"),
    "C206": ("Cessna 206", "Cessna 206"),
    "C210": ("Cessna 210", "Cessna 210"),
    "C310": ("Cessna 310", "Cessna 310"),
    "C340": ("Cessna 340", "Cessna 340"),
    "C414": ("Cessna 414", "Cessna 414"),
    "C421": ("Cessna 421", "Cessna 421"),
    "P28A": ("Cherokee", "Piper Cherokee"),
    "P28B": ("Cherokee", "Piper Cherokee"),
    "P28R": ("Arrow", "Piper Arrow"),
    "P32R": ("Saratoga", "Piper Saratoga"),
    "PA32": ("Cherokee 6", "Piper Cherokee Six"),
    "PA34": ("Seneca", "Piper Seneca"),
    "PA44": ("Seminole", "Piper Seminole"),
    "PA46": ("Malibu", "Piper Malibu"),
    "PA31": ("Navajo", "Piper Navajo"),
    "PA18": ("Super Cub", "Piper Super Cub"),
    "PA24": ("Comanche", "Piper Comanche"),
    "BE33": ("Bonanza", "Beech Bonanza"),
    "BE35": ("Bonanza", "Beech Bonanza"),
    "BE36": ("Bonanza", "Beech Bonanza"),
    "BE55": ("Baron", "Beech Baron"),
    "BE58": ("Baron", "Beech Baron"),
    "BE76": ("Duchess", "Beech Duchess"),
    "M20P": ("Mooney", "Mooney M20"),
    "M20T": ("Mooney", "Mooney M20 Turbo"),
    "SR20": ("Cirrus", "Cirrus SR20"),
    "SR22": ("Cirrus", "Cirrus SR22"),
    "S22T": ("Cirrus", "Cirrus SR22T"),
    "DA40": ("Diamond", "Diamond DA40"),
    "DA42": ("Diamond", "Diamond DA42"),
    "DA62": ("Diamond", "Diamond DA62"),
    "AA5": ("Grumman", "Grumman Tiger"),
    # Helicopters
    "EC35": ("H135", "Airbus H135"),
    "EC45": ("H145", "Airbus H145"),
    "EC30": ("H130", "Airbus H130"),
    "AS50": ("AStar", "Airbus AS350 AStar"),
    "AS55": ("TwinStar", "Airbus AS355"),
    "R22": ("R22", "Robinson R22"),
    "R44": ("R44", "Robinson R44"),
    "R66": ("R66", "Robinson R66"),
    "B06": ("Bell 206", "Bell 206 JetRanger"),
    "B407": ("Bell 407", "Bell 407"),
    "B429": ("Bell 429", "Bell 429"),
    "B412": ("Bell 412", "Bell 412"),
    "B505": ("Bell 505", "Bell 505"),
    "S76": ("S-76", "Sikorsky S-76"),
    "S92": ("S-92", "Sikorsky S-92"),
    "H60": ("Black Hawk", "UH-60 Black Hawk"),
    "A109": ("AW109", "Leonardo AW109"),
    "A119": ("AW119", "Leonardo AW119"),
    "A139": ("AW139", "Leonardo AW139"),
    "A169": ("AW169", "Leonardo AW169"),
    "H47": ("Chinook", "CH-47 Chinook"),
    "V22": ("Osprey", "V-22 Osprey"),
    # Military
    "C17": ("C-17", "C-17 Globemaster"),
    "C130": ("C-130", "C-130 Hercules"),
    "C30J": ("C-130J", "C-130J Hercules"),
    "C5M": ("C-5", "C-5M Galaxy"),
    "K35R": ("KC-135", "KC-135 Stratotanker"),
    "E3TF": ("E-3", "E-3 Sentry (AWACS)"),
    "P8": ("P-8", "P-8 Poseidon"),
    "F16": ("F-16", "F-16 Fighting Falcon"),
    "F15": ("F-15", "F-15 Eagle"),
    "F35": ("F-35", "F-35 Lightning II"),
    "F18S": ("F/A-18", "F/A-18 Super Hornet"),
    "A10": ("A-10", "A-10 Thunderbolt"),
    "T38": ("T-38", "T-38 Talon"),
}

# Manufacturer spellings that str.title() gets wrong.
MAKER_FIX = {
    "Mcdonnell-Douglas": "McDonnell Douglas",
    "Mcdonnell Douglas": "McDonnell Douglas",
    "Airbus Helicopters": "Airbus",
    "Hawker Beechcraft": "Hawker",
    "Bae": "BAe",
    "Atr": "ATR",
    "Socata": "Socata",
    "De Havilland Canada": "De Havilland",
}


def load_types(path: str | None) -> dict[str, list[str]]:
    if path:
        raw = Path(path).read_bytes()
    else:
        with urllib.request.urlopen(TYPES_URL, timeout=60) as resp:
            raw = resp.read()
    try:
        raw = gzip.decompress(raw)
    except OSError:
        pass
    text = raw.decode("utf-8")
    return json.loads(text[text.index("{"): text.rindex("}") + 1])


def tidy_name(icao_name: str) -> str:
    """'BOEING 737 MAX 9' -> 'Boeing 737 MAX 9'; 'AIRBUS A-320' -> 'Airbus A320'."""
    words = icao_name.split()
    maker = []
    while words and re.fullmatch(r"[A-Z][A-Z.&'-]*", words[0]) and len(maker) < 3:
        maker.append(words.pop(0))
    maker_s = " ".join(w.title() for w in maker)
    maker_s = MAKER_FIX.get(maker_s, maker_s)
    model = " ".join(words)
    model = re.sub(r"\bA-(\d{3})", r"A\1", model)       # Airbus A-320 -> A320
    model = re.sub(r"\s*\([^)]*\)", "", model).strip()  # drop "(long wing)" etc.
    name = (maker_s + " " + model).strip() if model else maker_s
    if len(name) > NAME_MAX:
        # Keep whole words; models alone are usually clear enough.
        cut = name[:NAME_MAX + 1].rsplit(" ", 1)[0]
        name = cut if len(cut) >= 6 else name[:NAME_MAX]
    return name


def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main() -> None:
    types = load_types(sys.argv[1] if len(sys.argv) > 1 else None)
    missing = [c for c in CURATED if c not in types]
    if missing:
        sys.exit(f"curated designators not in the ICAO list: {missing}")
    for code, (short, name) in CURATED.items():
        if len(short) > SHORT_MAX or len(name) > NAME_MAX:
            sys.exit(f"{code}: name too long ({short!r} / {name!r})")

    rows = []
    for code in sorted(types):
        if not re.fullmatch(r"[A-Z0-9]{2,4}", code):
            continue
        if code in CURATED:
            short, name = CURATED[code]
        else:
            short, name = "", tidy_name(types[code][0])
        rows.append((code, short, name))

    OUT_H.parent.mkdir(parents=True, exist_ok=True)
    OUT_H.write_text(
        "#pragma once\n\n"
        "// Generated by scripts/build_aircraft_types.py -- do not edit.\n\n"
        "#include <cstddef>\n\n"
        "namespace data::aircraft_types {\n\n"
        "struct TypeName {\n"
        "  char code[5];\n"
        "  /** Tag name (\"737 MAX 9\"), or \"\" to show the designator. */\n"
        "  const char* short_name;\n"
        "  /** Flight card name (\"Boeing 737 MAX 9\"). */\n"
        "  const char* name;\n"
        "};\n\n"
        f"constexpr size_t kTypeCount = {len(rows)};\n"
        "extern const TypeName kTypes[kTypeCount];  // sorted by code\n\n"
        "/** Entry for an ICAO type designator, or nullptr. */\n"
        "const TypeName* find(const char* code);\n\n"
        "}  // namespace data::aircraft_types\n"
    )
    body = ",\n".join(
        f"    {{{c_str(c)}, {c_str(s)}, {c_str(n)}}}" for c, s, n in rows
    )
    OUT_CPP.write_text(
        "// Generated by scripts/build_aircraft_types.py -- do not edit.\n"
        "// Source: tar1090-db icao_aircraft_types2.js (ICAO Doc 8643 type\n"
        "// designators), with hand-written names for common types.\n\n"
        '#include "data/aircraft_types.h"\n\n'
        "#include <cstring>\n\n"
        "namespace data::aircraft_types {\n\n"
        f"const TypeName kTypes[kTypeCount] = {{\n{body},\n}};\n\n"
        "const TypeName* find(const char* code) {\n"
        "  if (code == nullptr || code[0] == '\\0') {\n"
        "    return nullptr;\n"
        "  }\n"
        "  size_t lo = 0;\n"
        "  size_t hi = kTypeCount;\n"
        "  while (lo < hi) {\n"
        "    const size_t mid = (lo + hi) / 2;\n"
        "    const int c = strcmp(kTypes[mid].code, code);\n"
        "    if (c == 0) {\n"
        "      return &kTypes[mid];\n"
        "    }\n"
        "    if (c < 0) {\n"
        "      lo = mid + 1;\n"
        "    } else {\n"
        "      hi = mid;\n"
        "    }\n"
        "  }\n"
        "  return nullptr;\n"
        "}\n\n"
        "}  // namespace data::aircraft_types\n"
    )
    print(f"wrote {len(rows)} types ({len(CURATED)} hand-named) to {OUT_CPP}")


if __name__ == "__main__":
    main()
