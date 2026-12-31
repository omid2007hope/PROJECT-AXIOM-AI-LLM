#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
#
# Copyright (c) 2026 Omid Teimory. All Rights Reserved.
#
# PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
# Permission to view, clone, or compile this file is granted strictly on the
# condition precedent of full compliance with the root ./LICENSE file.
# Copying snippets, modifying, creating derivative works, redistributing,
# commercial/SaaS use, and AI/ML training (reserved under EU Directive
# 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
# Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.
#

"""
Project Axiom — Unified Layout-Aware Corpus & Vision Extractor (Tier 1 + Tier 2)

Ingests multimodal documents (PDF, DOCX, TXT, MD, and raster images) and outputs
STRICTLY normalized .md and .png files:
- <output_dir>/text/<stem>.md       (Context-preserving Markdown: headings, prose,
                                       tables, code, math, interleaved ![caption](...) links)
- <output_dir>/images/*.png         (Filtered raster + vector figures, normalized PNG)
- <output_dir>/symbols/*_symbols.md (Optional secondary view via --symbols-view)

Or in --flat mode:
- <output_dir>/<stem>.md
- <output_dir>/images/*.png

Only .md and .png output formats are ever written.
"""

"""
python core/tools/scripts/gen_corpus.py --input-dir core/pdfs --output-dir core/pdfs --no-images --strip-exercises
"""

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass, field
import hashlib
import io
import math
import os
from pathlib import Path
import posixpath
import re
import statistics
import sys
from typing import Dict, List, Optional, Sequence, Set, Tuple
import unicodedata
import xml.etree.ElementTree as ET
import zipfile

try:
    from PIL import Image, ImageStat

    HAVE_PIL = True
except ImportError:
    HAVE_PIL = False

try:
    import pymupdf as pdf_engine

    HAVE_PYMUPDF = True
except ImportError:
    try:
        import fitz as pdf_engine

        HAVE_PYMUPDF = True
    except ImportError:
        HAVE_PYMUPDF = False

try:
    import pypdf

    HAVE_PYPDF = True
except ImportError:
    HAVE_PYPDF = False

# =========================================================================
# Unicode Normalization Maps & Regex Patterns
# =========================================================================

LIGATURE_MAP = {
    "\ufb00": "ff",
    "\ufb01": "fi",
    "\ufb02": "fl",
    "\ufb03": "ffi",
    "\ufb04": "ffl",
    "\ufb05": "ft",
    "\ufb06": "st",
    "\u2018": "'",
    "\u2019": "'",
    "\u201a": "'",
    "\u201b": "'",
    "\u201c": '"',
    "\u201d": '"',
    "\u201e": '"',
    "\u201f": '"',
    "\u2010": "-",  # hyphen
    "\u2011": "-",  # non-breaking hyphen
    "\u2012": "-",  # figure dash
    "\u2013": "-",  # en-dash
    "\u2212": "-",  # minus sign
    "\u2215": "/",  # division slash
    "\u2044": "/",  # fraction slash
    "\u2217": "*",  # asterisk operator
    "\u223c": "~",  # tilde operator
    "\u02dc": "~",  # small tilde
    "\u02c6": "^",  # modifier circumflex
    "\u00b5": "\u03bc",  # micro sign -> Greek mu
    "\u03f5": "\u03b5",  # lunate epsilon -> Greek epsilon
    "\u01eb": "\u03b5",  # o-ogonek PDF epsilon -> Greek epsilon
    "\u03d5": "\u03c6",  # phi symbol -> Greek phi
    "\u2206": "\u0394",  # increment -> Greek Delta
    "\u2126": "\u03a9",  # ohm sign -> Greek Omega
    "\u00a0": " ",
    "\u2026": "...",
}

INVISIBLE_PATTERN = re.compile(
    r"[\u00ad\u200b-\u200f\u202a-\u202e\u2060\ufeff\ufffd\ufffe\uffff"
    r"\ufe00-\ufe0f\u239b-\u23b3\u2327]"
)
TEX_WRAP_ARROW_PATTERN = re.compile(r"\u21a9\u2192|\u21a9")
TEX_FF_LIGATURE_PATTERN = re.compile(r"(?<=[A-Za-z])\u21b5|\u21b5(?=[A-Za-z])")
DOUBLE_CURLY_QUOTE_PATTERN = re.compile(r"\u2018\u2018|\u2019\u2019")
DECOMPOSED_COPYRIGHT_PATTERN = re.compile(r"[cC]\u20dd")
CALCULUS_FRACTION_L_PATTERN = re.compile(r"\bd([xyzuvwf])ld([xyzts])\b")
EM_DASH_ARROW_PATTERN = re.compile(r"\s*(?:[\u2014\u2015]-*|-{2,})\s*>")
DETACHED_ACUTE_PATTERN = re.compile(r"\u00b4([A-Za-z])")
DETACHED_GRAVE_PATTERN = re.compile(r"(?<=[A-Za-z])\s+\u0060([AEIOUaeiou])(?![A-Za-z0-9_]*\u0060)")
DETACHED_DIAERESIS_PATTERN = re.compile(r"\u00a8([A-Za-z])")
DETACHED_RING_PATTERN = re.compile(r"\u02da([A-Za-z])")
DETACHED_MACRON_PATTERN = re.compile(r"[\u00af\u203e]([A-Za-z\u0131])")
DETACHED_DOT_PATTERN = re.compile(r"\u02d9([A-Za-z])")
TRAILING_OVERLINE_PATTERN = re.compile(r"([A-Za-z])\u203e")
GUILLEMET_COMMENT_PATTERN = re.compile(r"[\u2329\u3008]{2}\s*(.*?)\s*[\u232a\u3009]{2}")
ELL_WORD_PATTERN = re.compile(r"\b\u2113\s*(ess|ength)\b")
LIGATURE_GLUE_PATTERN = re.compile(
    r"([oO]|[tT][uU])\ufb00(?=(?:the|to|into|back|error|from|with|and|for|in|on|at|of|by|up|out)\b)"
)
GARBLED_SYMBOL_PATTERN = re.compile(
    r"[\u21e0-\u21ff\u2300-\u2307\u230c-\u2328\u232b-\u23ff\u2700-\u27bf]"
)
TEX_EXTENSION_MAP = {
    "p": "\u221a",
    "X": "\u2211",
    "P": "\u2211",
    "Q": "\u220f",
    "Y": "\u220f",
    "W": "\u22c1",
    "_": "\u22c1",
    "S": "\u22c3",
    "T": "\u22c2",
    "R": "\u222b",
    "Z": "\u222b",
}
TEX_EXTENSION_STRIP = set("\u00a8\u00a9\u00ab{}|()z")
STMARY_MAP = {"\x00": "\u2190", "\x01": "\u2192"}
NOT_OVERLAY_MAP = {
    "=": "\u2260",
    "\u2208": "\u2209",
    "<": "\u226e",
    ">": "\u226f",
    "\u2261": "\u2262",
    "\u2286": "\u2288",
}
NOT_OVERLAY_PATTERN = re.compile(r"\u0338\s*([=\u2208<>\u2261\u2286])")

CID_PATTERN = re.compile(r"\(cid:\d+\)")
PAGE_NUMBER_PATTERN = re.compile(
    r"^\s*(?:page\s*)?\d+(?:\s*(?:/|of)\s*\d+)?\s*$", re.IGNORECASE
)
ROMAN_PAGE_PATTERN = re.compile(r"^\s*[ivxlcdm]{1,6}\s*$", re.IGNORECASE)
PRESSBOOKS_PIPE_CHROME_PATTERN = re.compile(
    r"^\s*(?:(?:\d{1,4}|[ivxlcdm]{1,6})\s*\|\s*[^|]{2,110}|[^|]{2,110}\s*\|\s*(?:\d{1,4}|[ivxlcdm]{1,6}))\s*$",
    re.IGNORECASE,
)
TOC_LEADER_PATTERN = re.compile(r"(?:\.{4,}|(?:\.\s){4,}|[•·]{3,})\s*\d*\s*$")
BULLET_LEADER_RUN_PATTERN = re.compile(r"[•·]{2,}")
FILL_BLANK_UNDERSCORE_PATTERN = re.compile(r"_{4,}")
WATERMARK_PATTERN = re.compile(
    r"^\s*(?:confidential|draft|do not distribute|internal use only|"
    r"this page intentionally left blank\.?|intentionally left blank\.?|"
    r"all rights reserved\.?|downloaded from\b.*|copyright\s*(?:©|\(c\))?\s*\d{4}.*|"
    r"published through\s+.*|first published\s+.*\b(?:19|20)\d{2}\b.*|"
    r"isbn[\s:-]+.*|©\s*.*\b(?:19|20)\d{2}\b.*|"
    r"accept all cookies.*|we use cookies.*|cookie policy.*|privacy policy.*)\s*$",
    re.IGNORECASE,
)
PURE_JUNK_RUN_PATTERN = re.compile(r"^\s*([A-Za-z.=~*#•·\-])\1{5,}\s*$")
REPEATED_LETTER_NOISE_PATTERN = re.compile(r"\b([A-Za-z])\1{4,}\b")
LIST_ITEM_PATTERN = re.compile(
    r"^\s*(?:[-*•●▪◦]|\d{1,3}[.)]|\([a-zA-Z0-9]{1,3}\)|\[\d{1,3}\])\s+"
)
STANDALONE_MARKER_PATTERN = re.compile(
    r"^\s*(?:[•●▪◦]|\d{1,3}[.)]|\([a-zA-Z0-9]{1,3}\)|\[\d{1,3}\])\s*$"
)
INLINE_BULLET_PATTERN = re.compile(r"\s+\u2022\s+")
CAPTION_PATTERN = re.compile(
    r"^(?:Figure|Fig\.?|Diagram|Chart|Scheme|Plate|Table|Listing)\s*(?:[A-Za-z]\.)?\d+[\.:a-zA-Z0-9\-]*",
    re.IGNORECASE,
)
ORPHAN_FIGURE_CAPTION_PATTERN = re.compile(
    r"^\s*(?:Figure|Fig\.?)\s*(?:[A-Za-z]\.)?\d+(?:\.\d+)*\b", re.IGNORECASE
)
STRICT_FIGURE_CAPTION = re.compile(
    r"^\s*(?:Figure|Fig\.?)\s*(?:[A-Za-z]\.)?\d+(?:\.\d+)*[.:]\s+", re.IGNORECASE
)
ORPHAN_TABLE_ATTRIB_CAPTION_PATTERN = re.compile(
    r"^\s*Table\s*(?:[A-Za-z]\.)?\d+(?:\.\d+)*\.?\s+.*\bby\s+[A-Z]\.", re.IGNORECASE
)
REFERENCE_HEADING_PATTERN = re.compile(
    r"^#{1,3}\s*(?:references|bibliography|works cited)\s*$", re.IGNORECASE
)
ATTRIBUTION_HEADING_PATTERN = re.compile(
    r"^#{1,3}\s*(?:attributions?|image attributions?)\s*$", re.IGNORECASE
)
FRONTMATTER_SECTION_HEADING_PATTERN = re.compile(
    r"^#{1,3}\s*(?:preface|about the book|acknowledgements?|acknowledgments?|dedication|contents|table of contents)\s*$",
    re.IGNORECASE,
)
CHAPTER_HEADING_PATTERN = re.compile(
    r"^#{1,3}\s*(?:chapter\s+\d+|part\s+\d+|unit\s+\d+)\b", re.IGNORECASE
)
BACKMATTER_HEADING_PATTERN = re.compile(
    r"^#{1,3}\s*(?:about the authors?|versioning history|colophon|"
    r"index(?:\s+of\s+[a-z][a-z\s]{1,30})?|"
    r"(?:subject|author|name|general|pseudocode|symbol)\s+index|"
    r"(?:image|figure|photo|illustration)\s+credits|credits)\s*$",
    re.IGNORECASE,
)
EXERCISE_HEADING_PATTERN = re.compile(
    r"^#{1,3}\s*(?:exercises?|problems?|review\s+questions?)\s*$", re.IGNORECASE
)
FRONTMATTER_BOILERPLATE_PATTERN = re.compile(
    r"(?:is licensed under a creative commons|available under a creative commons|"
    r"cc by(?:-sa|-nc|-nd)?\s*\d\.\d|download (?:for free from the|this book at)|"
    r"please report errors at|sample apa-style citation|"
    r"paperback edition\s*-|pre-publication draft|"
    r"^\s*(?:1\s+2\s+3\s+4|10\s+9\s+8\s+7)\b|"
    r"cover image attribution|generic licen[cs]e\.?|^licen[cs]e\.?$|"
    r"^where otherwise noted\.?$|produced with pressbooks|rendered with prince|"
    r"open educational resources\s*\(oer\)|bccampus(?:\s+victoria|\s+open education)?|"
    r"adoption of an open textbook form|if you redistribute all or part of this book|"
    r"the cc licen[cs]e permits you to|for more information about this project|"
    r"this textbook can be referenced|retrieved from https?://|"
    r"new to this edition are more examples)",
    re.IGNORECASE,
)
CITATION_LINE_PATTERN = re.compile(
    r"(?:^\s*\[\d+\]|\bet\s+al\.|\b(?:19|20)\d{2}[a-z]?\b|\bdoi:|\barXiv:)",
    re.IGNORECASE,
)
URL_TOKEN_PATTERN = re.compile(
    r"^(?:https?://|www\.|ftp://|[a-zA-Z0-9_./\\:-]+/[a-zA-Z0-9_./\\:-]+)"
)
CONTAINS_URL_PATTERN = re.compile(r"https?://|www\.", re.IGNORECASE)
ANGLE_TEMPLATE_PATTERN = re.compile(r"<[A-Za-z_][A-Za-z0-9_./:]*>")
GLOSSARY_DEFINITION_PATTERN = re.compile(
    r"^[A-Za-z][A-Za-z0-9\s()\-/']{1,55}:\s+[a-z][^{};=<>]*$"
)
FIELD_SPEC_PATTERN = re.compile(r"^[A-Za-z][A-Za-z0-9_]*\s+-\s+\S")
PROSE_COLON_SPACE_PATTERN = re.compile(
    r"(?<=[A-Za-z]{2}):(?=[A-Za-z])|(?<=[A-Za-z]):(?=[A-Za-z]{2})"
)
SQL_KEYWORD_GLUE = re.compile(
    r"([a-z0-9_])((?:INNER|LEFT|RIGHT|FULL|CROSS)\s+JOIN|ORDER\s+BY|GROUP\s+BY)\b"
)
COURSE_BOILERPLATE_PATTERN = re.compile(
    r"(?:submit a screenshot of your\b|"
    r"download the following script:\s*\S+|"
    r"to download the script to generate this database|"
    r"^\s*also see appendix\s+[A-Z0-9]+\b)",
    re.IGNORECASE,
)
BARE_FIGURE_CAPTION_PATTERN = re.compile(
    r"^\s*(?:See\s+)?(?:Figure|Fig\.?)\s*(?:[A-Za-z]\.)?\d+(?:\.\d+)*\.?\s*$",
    re.IGNORECASE,
)
SPACED_FD_ARROW_PATTERN = re.compile(r"\s*(?:-\s+){1,5}->\s*")
KEY_TERMS_HEADER_PATTERN = re.compile(
    r"^(?:#{1,3}\s+)?Key Terms(?:\s+and\s+Abbrev[a-z]*)?\s*$", re.IGNORECASE
)

MONOSPACE_HINTS = (
    "courier",
    "consolas",
    "mono",
    "inconsolata",
    "menlo",
    "fira",
    "sourcecode",
    "fixed",
    "cmtt",
    "lmtt",
    "sfmono",
    "jetbrains",
    "hack",
)

DIAGRAM_FONT_HINTS = (
    "line10",
    "linew10",
    "lcircle",
    "lasy",
    "xyatip",
    "xybtip",
    "xydash",
    "xycirc",
    "xycmat",
    "xybsql",
    "xyeuat",
    "xyeubt",
    "dingbats",
    "zapfdingbats",
    "ccicons",
    "applesymbols",
    "wingdings",
    "webdings",
    "marvosym",
    "fontawesome",
)

SOFT_SUFFIX_STARTS = (
    "est",
    "er",
    "ed",
    "ence",
    "ency",
    "ent",
    "ented",
    "ing",
    "ies",
    "ied",
    "ily",
    "plies",
    "ply",
    "ple",
    "tion",
    "sion",
    "ment",
    "ness",
)

ALWAYS_JOINED_STEMS = (
    "anytime",
    "carefree",
    "daytime",
    "dislike",
    "inbound",
    "interface",
    "internal",
    "interpret",
    "interrupt",
    "interval",
    "lifelike",
    "lifetime",
    "likely",
    "meantime",
    "minimal",
    "minimum",
    "minimiz",
    "nighttime",
    "outbound",
    "outcome",
    "outline",
    "output",
    "outside",
    "overflow",
    "overhead",
    "overlap",
    "overload",
    "overrid",
    "oversized",
    "overtime",
    "overview",
    "pastime",
    "postfix",
    "precis",
    "predefined",
    "predict",
    "prefer",
    "prepar",
    "present",
    "preserv",
    "prevent",
    "previous",
    "rebound",
    "redefined",
    "sometime",
    "unchecked",
    "undefined",
    "undersized",
    "unlike",
    "warlike",
)

COMPOUND_CONNECTOR_WORDS = {
    "a",
    "an",
    "and",
    "as",
    "at",
    "beyond",
    "by",
    "const",
    "for",
    "from",
    "in",
    "init",
    "of",
    "on",
    "or",
    "past",
    "per",
    "such",
    "the",
    "to",
    "via",
    "vs",
    "with",
}

COMPOUND_TRAILER_WORDS = {
    "aware",
    "based",
    "bound",
    "checked",
    "declaration",
    "defined",
    "delimited",
    "dependent",
    "expression",
    "free",
    "independent",
    "library",
    "like",
    "only",
    "oriented",
    "prone",
    "safe",
    "sized",
    "specific",
    "statement",
    "statements",
    "style",
    "time",
}

BOUND_LATIN_PREFIXES = {
    "ab",
    "ad",
    "be",
    "com",
    "con",
    "de",
    "dis",
    "em",
    "en",
    "ex",
    "for",
    "il",
    "im",
    "in",
    "ir",
    "mis",
    "ob",
    "per",
    "pre",
    "pro",
    "re",
    "sub",
    "un",
}

PSEUDOCODE_SIGNATURE = re.compile(
    r"^[A-Z][A-Za-z0-9_]*\s*\([^)]{0,120}\)\s*:\s*$"
)
PSEUDOCODE_KEYWORD = re.compile(
    r"^(?:for|while|if|else|elif|elsif|return|swap|repeat|until|choose|"
    r"output|halt|let|call|print|sing|do|end)\b",
    re.IGNORECASE,
)

KEEP_HYPHEN_PREFIXES = {
    "anti",
    "auto",
    "bi",
    "built",
    "co",
    "cross",
    "e",
    "ex",
    "full",
    "half",
    "high",
    "in",
    "inter",
    "intra",
    "low",
    "meta",
    "micro",
    "mid",
    "mini",
    "multi",
    "near",
    "non",
    "off",
    "on",
    "out",
    "over",
    "post",
    "pre",
    "pseudo",
    "quasi",
    "re",
    "real",
    "self",
    "semi",
    "single",
    "super",
    "time",
    "two",
    "ultra",
    "under",
    "up",
    "well",
    "zero",
}

PROSE_STOPWORDS = {
    "a", "about", "all", "also", "an", "any", "are", "be", "because", "been",
    "between", "but", "by", "can", "could", "did", "does", "each", "from",
    "had", "has", "have", "however", "into", "it", "its", "just", "may",
    "more", "most", "must", "of", "only", "other", "our", "should", "some",
    "such", "than", "that", "the", "their", "there", "therefore", "these",
    "they", "this", "those", "through", "to", "very", "was", "we", "were",
    "when", "where", "which", "will", "with", "without", "would", "you",
}

CONTINUATION_END_WORDS = {
    "a", "an", "the", "of", "in", "to", "for", "with", "on", "at", "by",
    "from", "as", "into", "about", "like", "through", "after", "over",
    "between", "under", "within", "without", "and", "or", "nor", "but",
    "if", "than", "that", "which", "who", "whose", "where", "when", "while",
    "is", "are", "was", "were", "be", "been", "being", "has", "have", "had",
    "will", "would", "can", "could", "may", "might", "must", "shall", "should",
    "called", "using", "see", "refer", "shown", "including", "contains",
    "represents", "creates", "uses", "your", "their", "our", "its", "this",
    "these", "those", "each", "every", "some", "any", "such",
}

# Strict case-sensitive SQL statement starters (prevents matching prose/headings like
# "Create Database", "Update Anomaly", "SELECT Statement", "INSERT statements...")
SQL_PROSE_HEADING_REJECT = re.compile(
    r"^\s*(?:SELECT|INSERT|UPDATE|DELETE|CREATE|ALTER|DROP|FOREIGN\s+KEY|PRIMARY\s+KEY)\s+"
    r"(?:statements?|command|clause|syntax|rules?|examples?|anomal(?:y|ies)|constraint|database\s*$|table\s*$)",
    re.IGNORECASE,
)

SQL_STARTER_PATTERN = re.compile(
    r"^\s*(?:"
    r"CREATE\s+(?:TABLE|DATABASE|VIEW|INDEX|SCHEMA|PROCEDURE|TRIGGER)\s+[A-Za-z_<\[][A-Za-z0-9_\.\[\]<>]*|"
    r"ALTER\s+(?:TABLE|DATABASE|VIEW)\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*|"
    r"DROP\s+(?:TABLE|DATABASE|VIEW|INDEX)\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*|"
    r"(?:USE|Use)\s+[A-Za-z_][A-Za-z0-9_]*\s*$|(?:GO|Go)\s*$|"
    r"SELECT(?:\s+(?:DISTINCT\s+|\*|[A-Za-z_\[('\"])|\s*$)|"
    r"INSERT\s+(?:(?:INTO|into)\s+)?[A-Za-z_\[][A-Za-z0-9_\.\[\]]*(?:\s*\(|\s*$|\s+SELECT\b|\s+VALUES\b|\s+\[)|"
    r"UPDATE\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*\s*$|"
    r"DELETE\s+(?:FROM\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*|\[FROM\]|\s*$)|"
    r"SET\s+IDENTITY_INSERT\b|"
    r"sp_addtype\b|"
    r"(?:CONSTRAINT|Constraint)\s+[A-Za-z_][A-Za-z0-9_]*\b|"
    r"(?:PRIMARY|Primary|FOREIGN|Foreign)\s+(?:KEY|Key)\s*\(\s*[A-Za-z_\[][A-Za-z0-9_,\s\[\]]*\)|"
    r"(?:REFERENCES|References)\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*|"
    r"(?:CHECK|Check)\s*\([^;\n]{2,140}\)?|"
    r"(?:ADD|Add)\s+(?:CONSTRAINT|Constraint|FOREIGN\s+KEY|Foreign\s+Key|[A-Za-z_][A-Za-z0-9_]*\s+(?:int|bit|char|varchar|money|numeric|decimal|date|datetime|smallint|tinyint|float|real))\b"
    r")"
)

SQL_CLAUSE_PATTERN = re.compile(
    r"^\s*(?:"
    r"FROM\s+[A-Za-z_\[][A-Za-z0-9_\.\[\],\s]*|"
    r"WHERE\s+.+|"
    r"GROUP\s+BY\s+.+|"
    r"ORDER[Y]?\s+BY\s+.+|"
    r"HAVING\s+.+|"
    r"(?:VALUES|Values)\s*\(|"
    r"(?:SET|Set)\s+[A-Za-z_][A-Za-z0-9_\.]*\s*=|"
    r"(?:INNER|LEFT(?:\s+OUTER)?|RIGHT(?:\s+OUTER)?|FULL(?:\s+OUTER)?|CROSS)\s+JOIN\s+.+|"
    r"JOIN\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*\s+(?:ON|on)\b|"
    r"ON\s+[A-Za-z_\[][A-Za-z0-9_\.\[\]]*\s*=|"
    r"(?:UNION(?:\s+ALL)?|INTERSECT|EXCEPT|Except)\s*$"
    r")"
)

# Column definition requires EITHER a sized type like CHAR(10)/Numeric(8,2), a bracketed
# column name like [OrderID] int, OR an explicit SQL column modifier (NOT NULL/NULL/IDENTITY/PRIMARY KEY/DEFAULT/CHECK/UNIQUE/trailing comma).
SQL_COLUMN_DEF_PATTERN = re.compile(
    r"^\s*(?:"
    r"\[[A-Za-z_][A-Za-z0-9_ ]*\]\s+(?:int|integer|smallint|tinyint|bigint|bit|char|varchar|nvarchar|text|numeric|decimal|money|smallmoney|float|real|date|datetime|smalldatetime|timestamp|binary|varbinary|image|uniqueidentifier)\b|"
    r"[A-Za-z_][A-Za-z0-9_]*\s+(?:char|varchar|nvarchar|numeric|decimal|binary|varbinary)\s*\(\s*\d+(?:\s*,\s*\d+)?\s*\)|"
    r"[A-Za-z_][A-Za-z0-9_]*\s+(?:int|integer|smallint|tinyint|bigint|bit|char|varchar|nvarchar|text|numeric|decimal|money|smallmoney|float|real|date|datetime|smalldatetime|timestamp|binary|varbinary|image|uniqueidentifier|currency|logical|sin)\b"
    r"(?:\s*\([^)]*\))?\s*(?:NOT\s+NULL|NULL|IDENTITY|PRIMARY\s+KEY|UNIQUE|DEFAULT|CHECK|REFERENCES|,|\))"
    r")",
    re.IGNORECASE,
)

SQL_SYNTAX_TEMPLATE_PATTERN = re.compile(
    r"^\s*\[(?:CONSTRAINT|FOREIGN\s+KEY|ON|FOR|WHERE)\b|"
    r"^\s*(?:UNIQUE|DEFAULT|CHECK)\s+(?:\[|\{|NOT\s+FOR\s+REPLICATION)|"
    r"^\s*DEFAULT\s+VALUES\s*\||"
    r"^\s*INSERT\s+\[INTO\]\b|"
    r"^\s*Optional\s+table\s+Constraints\s*$|"
    r"^\s*ColumnName,\s*Datatype\b",
    re.IGNORECASE,
)

SQL_VALUE_TUPLE_PATTERN = re.compile(
    r"^\s*\(\s*'[^']*'(?:\s*,\s*(?:'[^']*'|\d+(?:\.\d+)?|NULL))+\s*\)[,;]?\s*$"
)

MATH_OPERATORS = set(
    "=<>±×÷∑∏∫∂∇√∞≈≠≤≥∈∉⊂⊃∪∩∀∃→←↔⇒⇔αβγδεζηθικλμνξπρστυφχψωΔΘΛΞΠΣΦΨΩ^_²³⁴⁵⁶⁷⁸⁹⁰⁻¹⁺"
)
MATH_UNICODE_EXCLUSION = set("ελ←→⇒⇔∀∃∅∈∉∏∑∩∪∫≠≤≥⊂⊃⊆⊇")
TEXT_EXTENSIONS = {".txt", ".text", ".md", ".markdown"}
IMAGE_EXTENSIONS = {".png", ".jpg", ".jpeg", ".webp", ".bmp", ".tif", ".tiff", ".gif"}

MIN_IMAGE_SIZE = 100
MIN_IMAGE_AREA = 25000
MAX_ASPECT_RATIO = 8.0
MIN_IMAGE_ENTROPY = 1.5
MIN_IMAGE_DEVIATION = 12.0
MAX_IMAGE_EDGE = 1536
DOCUMENT_LOGO_PAGES = 3
CORPUS_LOGO_DOCUMENTS = 5
VECTOR_DPI = 200
MINHASH_SIZE = 64
MINHASH_BANDS = 16
MINHASH_ROWS = 4
MINHASH_PRIME = (1 << 61) - 1
NEAR_DUPLICATE_THRESHOLD = 0.80

MINHASH_COEFFICIENTS: List[Tuple[int, int]] = [
    (
        (i * 2654435761 + 1013904223) % (MINHASH_PRIME - 1) + 1,
        (i * 1597334677 + 3812015801) % MINHASH_PRIME,
    )
    for i in range(1, MINHASH_SIZE + 1)
]


@dataclass
class PageItem:
    """Single positioned content unit on a document page."""

    bbox: Tuple[float, float, float, float]
    kind: str  # "heading", "prose", "code", "math", "table", "image"
    content: str
    raw_lines: List[str] = field(default_factory=list)
    is_bold_block: bool = False
    positioned_lines: List[Optional[Tuple[float, str]]] = field(default_factory=list)


@dataclass
class ExtractedDocument:
    """Structured extraction result ready for filtering and Markdown emission."""

    source_type: str
    page_count: int
    blocks: List[Tuple[str, str]]  # (kind, markdown_text)
    image_count: int
    scanned_pages: int = 0
    corrupt_characters: int = 0
    raw_characters: int = 0
    saved_images: List[Path] = field(default_factory=list)
    image_dhashes: List[int] = field(default_factory=list)
    image_digests: Set[str] = field(default_factory=set)


@dataclass
class CorpusState:
    """Cross-document deduplication and repeated-asset tracking state."""

    exact_hashes: Set[str] = field(default_factory=set)
    lsh_buckets: Dict[Tuple[int, Tuple[int, ...]], List[int]] = field(
        default_factory=lambda: defaultdict(list)
    )
    minhash_signatures: List[Tuple[int, ...]] = field(default_factory=list)
    paragraph_counts: Counter = field(default_factory=Counter)
    image_doc_counts: Counter = field(default_factory=Counter)
    corpus_dhashes: Set[int] = field(default_factory=set)


# =========================================================================
# Unicode, Text & Code/SQL Classification Helpers
# =========================================================================


def count_corrupt_characters(raw_text: str) -> Tuple[int, int]:
    """Counts unresolved CID tags, private-use codepoints, U+FFFD, and garbled icon glyphs."""
    if not raw_text:
        return 0, 0
    cid_chars = sum(len(match.group(0)) for match in CID_PATTERN.finditer(raw_text))
    garbled_chars = len(GARBLED_SYMBOL_PATTERN.findall(raw_text))
    bad_codepoints = sum(
        1 for ch in raw_text if ch == "\ufffd" or (0xE000 <= ord(ch) <= 0xF8FF)
    )
    return cid_chars + garbled_chars + bad_codepoints, len(raw_text)


def fold_math_alphanumerics(text: str) -> str:
    """Folds Unicode Mathematical Alphanumeric Symbols (U+1D400..U+1D7FF) to ASCII/Greek."""
    if not any(0x1D400 <= ord(ch) <= 0x1D7FF for ch in text):
        return text
    out: List[str] = []
    for ch in text:
        code = ord(ch)
        if 0x1D400 <= code <= 0x1D7FF:
            out.append(unicodedata.normalize("NFKC", ch))
        else:
            out.append(ch)
    return "".join(out)


def normalize_unicode(text: str) -> str:
    """Applies NFC + math-alphanumeric folding, repairs TeX ligatures, and strips PDF noise."""
    if not text:
        return ""
    text = fold_math_alphanumerics(text)
    text = unicodedata.normalize("NFC", text)

    text = DOUBLE_CURLY_QUOTE_PATTERN.sub('"', text)
    text = DECOMPOSED_COPYRIGHT_PATTERN.sub("\u00a9", text)
    text = NOT_OVERLAY_PATTERN.sub(
        lambda m: NOT_OVERLAY_MAP.get(m.group(1), m.group(0)), text
    )

    text = TEX_FF_LIGATURE_PATTERN.sub("ff", text)
    text = TEX_WRAP_ARROW_PATTERN.sub("", text)
    text = text.replace("\u21b5", "")

    if "\u00b4" in text:
        text = DETACHED_ACUTE_PATTERN.sub(
            lambda m: unicodedata.normalize("NFC", m.group(1) + "\u0301"), text
        )
    if "\u0060" in text:
        text = DETACHED_GRAVE_PATTERN.sub(
            lambda m: unicodedata.normalize("NFC", m.group(1) + "\u0300"), text
        )
    if "\u00a8" in text:
        text = DETACHED_DIAERESIS_PATTERN.sub(
            lambda m: unicodedata.normalize("NFC", m.group(1) + "\u0308"), text
        )
    if "\u02da" in text:
        text = DETACHED_RING_PATTERN.sub(
            lambda m: unicodedata.normalize("NFC", m.group(1) + "\u030a"), text
        )
    if "\u00af" in text or "\u203e" in text:
        text = DETACHED_MACRON_PATTERN.sub(
            lambda m: unicodedata.normalize(
                "NFC", ("i" if m.group(1) == "\u0131" else m.group(1)) + "\u0304"
            ),
            text,
        )
        text = TRAILING_OVERLINE_PATTERN.sub(
            lambda m: unicodedata.normalize("NFC", m.group(1) + "\u0304"), text
        )
    if "\u02d9" in text:
        text = DETACHED_DOT_PATTERN.sub(
            lambda m: unicodedata.normalize("NFC", m.group(1) + "\u0307"), text
        )
    if "\u2329" in text or "\u3008" in text:
        text = GUILLEMET_COMMENT_PATTERN.sub(r"// \1", text)
    if "\ufb00" in text:
        text = LIGATURE_GLUE_PATTERN.sub(r"\1ff ", text)

    # Collapse arrow runs like —>, ——>, ———-> cleanly to " -> " before normalizing em-dashes
    text = SPACED_FD_ARROW_PATTERN.sub(" -> ", text)
    text = EM_DASH_ARROW_PATTERN.sub(" -> ", text)
    text = text.replace("\u2014", " - ").replace("\u2015", " - ")

    for ligature, replacement in LIGATURE_MAP.items():
        if ligature in text:
            text = text.replace(ligature, replacement)

    if "\u2113" in text:
        text = ELL_WORD_PATTERN.sub(r"l\1", text)
    text = SQL_KEYWORD_GLUE.sub(r"\1 \2", text)
    text = CALCULUS_FRACTION_L_PATTERN.sub(r"d\1/d\2", text)
    text = CID_PATTERN.sub("", text)
    text = INVISIBLE_PATTERN.sub("", text)

    cleaned: List[str] = []
    for ch in text:
        code = ord(ch)
        if code in (9, 10) or (32 <= code < 127) or (
            code >= 160 and not (0xE000 <= code <= 0xF8FF)
        ):
            cleaned.append(ch)
        elif code == 13:
            cleaned.append("\n")
        else:
            cleaned.append(" ")
    return "".join(cleaned)


def normalize_template(text: str) -> str:
    """Normalizes digits to '#' for running header/footer template detection."""
    compact = " ".join(normalize_unicode(text).lower().split())
    return re.sub(r"\d+", "#", compact)


def strip_margin_numbers(text: str) -> str:
    """Strips leading/trailing Arabic or Roman page numbers from a header/footer candidate."""
    compact = " ".join(normalize_unicode(text).split())
    tokens = compact.split()
    while len(tokens) > 1 and (
        PAGE_NUMBER_PATTERN.match(tokens[0]) or ROMAN_PAGE_PATTERN.match(tokens[0])
    ):
        tokens.pop(0)
    while len(tokens) > 1 and (
        PAGE_NUMBER_PATTERN.match(tokens[-1]) or ROMAN_PAGE_PATTERN.match(tokens[-1])
    ):
        tokens.pop()
    return " ".join(tokens)


def is_contents_header(text: str) -> bool:
    core = strip_margin_numbers(text).lower()
    return core in {
        "contents",
        "table of contents",
        "list of figures",
        "list of tables",
        "list of algorithms",
        "list of listings",
    }


def is_index_header(text: str) -> bool:
    core = strip_margin_numbers(text).lower()
    if not core or len(core) > 48:
        return False
    if core in {"index", "subject index", "author index", "name index", "general index"}:
        return True
    if core.startswith("index of "):
        return True
    return len(core) <= 24 and core.endswith(" index")


def is_running_header(text: str) -> bool:
    """Detects running page headers/footers (ONLY call on margin-band, body-sized text)."""
    if not text:
        return False
    if (
        PAGE_NUMBER_PATTERN.match(text)
        or ROMAN_PAGE_PATTERN.match(text)
        or PRESSBOOKS_PIPE_CHROME_PATTERN.match(text)
        or is_contents_header(text)
        or is_index_header(text)
    ):
        return True
    compact_lower = " ".join(normalize_unicode(text).lower().split())
    if len(compact_lower) <= 110 and re.search(
        r"\spart\s+(?:\d+|[ivxlcdm]{1,6})$", compact_lower
    ):
        return True
    core = strip_margin_numbers(text)
    if not core or len(core) > 110:
        return False
    low = core.lower()
    if low in {
        "preface",
        "bibliography",
        "references",
        "exercises",
        "acknowledgments",
        "acknowledgements",
        "glossary",
        "appendix",
    } or low.startswith("preface to "):
        return True
    if re.match(r"^(?:chapter|section|appendix|part)\s+[A-Za-z0-9]+", low):
        return True
    if re.search(r"\s(?:chapter|section)\s+\d+(?:\.\d+)*$", low):
        return True
    if re.match(r"^\d+\.\s+[A-Z][A-Z0-9\s\-&,:]+$", core):
        return True
    if re.match(r"^\d+(?:\.\d+)+\.\s+[A-Z]", core):
        return True
    m = re.match(r"^\d+(?:\.\d+)+\.?\s+(.+)$", core)
    if m:
        rest = m.group(1)
        uppers = sum(1 for c in rest if "A" <= c <= "Z")
        lowers = sum(1 for c in rest if "a" <= c <= "z")
        if uppers >= 3 and lowers == 0:
            return True
    return False


def dehyphenate_join(previous: str, following: str) -> str:
    """Joins two wrapped lines while repairing broken soft hyphens (preserving URL hyphens)."""
    left = previous.rstrip()
    right = following.lstrip()
    if not left:
        return right
    if not right:
        return left

    if left.endswith("-") and len(left) >= 2 and left[-2].isalpha():
        last_token = left.split()[-1]
        if URL_TOKEN_PATTERN.match(last_token):
            return left + right
        internal_hyphens = last_token[:-1].count("-")
        if internal_hyphens >= 2 and (right[0].islower() or right[0].isupper()):
            return left + right
        match = re.search(r"([A-Za-z]+)-$", left)
        prefix = match.group(1).lower() if match else ""
        right_word = re.match(r"[A-Za-z]+", right)
        right_lower = right_word.group(0).lower() if right_word else ""
        joined_stem = prefix + right_lower
        is_soft_suffix = right_lower.startswith(SOFT_SUFFIX_STARTS) or joined_stem.startswith(
            ALWAYS_JOINED_STEMS
        )
        right_token = right.split()[0]
        if "-" in right_token and len(prefix) >= 2 and not is_soft_suffix:
            return left + right
        if internal_hyphens == 1:
            keep_chain = (
                prefix in COMPOUND_CONNECTOR_WORDS
                or right_lower in COMPOUND_TRAILER_WORDS
                or (prefix in KEEP_HYPHEN_PREFIXES and not is_soft_suffix)
            )
            if keep_chain and (right[0].islower() or right[0].isupper()):
                return left + right
            if right[0].islower() and len(prefix) >= 2:
                return left[:-1] + right
        keep_compound_trailer = (
            right_lower in COMPOUND_TRAILER_WORDS
            and len(prefix) >= 3
            and prefix not in BOUND_LATIN_PREFIXES
            and not is_soft_suffix
        )
        if right[0].islower() and len(prefix) >= 2 and not keep_compound_trailer and (
            prefix not in KEEP_HYPHEN_PREFIXES or is_soft_suffix
        ):
            return left[:-1] + right
        if right[0].islower() or right[0].isupper():
            return left + right
    return f"{left} {right}"


def is_monospace_span(font_name: str, flags: int) -> bool:
    """Detects monospace spans from PyMuPDF flags or font name."""
    if flags & 8:
        return True
    lower = font_name.lower()
    return any(hint in lower for hint in MONOSPACE_HINTS)


def is_diagram_font(font_name: str) -> bool:
    """Detects LaTeX picture/diagram glyph fonts that should not enter prose."""
    lower = (font_name or "").lower()
    return any(hint in lower for hint in DIAGRAM_FONT_HINTS)


def is_symbol_font(font_name: str) -> bool:
    """Detects Type-1 Symbol fonts (used for /0 -> ∅ empty-set normalization)."""
    lower = (font_name or "").lower()
    return "standardsyml" in lower or lower.endswith("symbol")


def translate_math_span(font_name: str, span_text: str) -> str:
    """Translates TeX extension, symbol, and stmary font glyphs to clean Unicode."""
    if not span_text:
        return ""
    lower = (font_name or "").lower()
    if "stmary" in lower:
        return "".join(STMARY_MAP.get(ch, ch) for ch in span_text)
    if (
        lower.endswith("-ex")
        or any(tag in lower for tag in ("cmex", "lmex", "txex", "pxex", "mathex", "fourier-mex"))
    ):
        out: List[str] = []
        for ch in span_text:
            code = ord(ch)
            if ch in TEX_EXTENSION_MAP:
                out.append(TEX_EXTENSION_MAP[ch])
            elif ch in TEX_EXTENSION_STRIP or code < 32 or (0x80 <= code <= 0x9F) or (0xE000 <= code <= 0xF8FF):
                continue
            else:
                out.append(ch)
        return "".join(out)
    if (
        lower.endswith("-sy")
        or any(tag in lower for tag in ("cmsy", "lmsy", "txsy", "pxsy", "-symbo"))
    ):
        translated = span_text.replace("7\u2212\u2192", "\u21a6").replace("7-\u2192", "\u21a6")
        return translated.replace("p", "\u221a")
    if is_symbol_font(font_name) and "/0" in span_text:
        return span_text.replace("/0", "\u2205")
    return span_text


def is_pseudocode_line(line: str, in_pseudo_context: bool = False) -> bool:
    """Detects textbook algorithmic pseudocode lines (signatures, assignments, control flow)."""
    s = line.strip()
    if not s or len(s) > 180:
        return False
    if (
        WATERMARK_PATTERN.match(s)
        or CAPTION_PATTERN.match(s)
        or PRESSBOOKS_PIPE_CHROME_PATTERN.match(s)
        or GLOSSARY_DEFINITION_PATTERN.match(s)
    ):
        return False
    if PSEUDOCODE_SIGNATURE.match(s):
        return True
    if s.startswith("//") and len(s) <= 120:
        return in_pseudo_context
    prose_hits = count_prose_words(s)
    if ("\u2190" in s or "\u2194" in s) and prose_hits <= (4 if in_pseudo_context else 2):
        if not (s.endswith(".") and prose_hits >= 2):
            return True
    if PSEUDOCODE_KEYWORD.match(s):
        if s.endswith(".") and prose_hits >= 2:
            return False
        if prose_hits <= (3 if in_pseudo_context else 1):
            if any(
                tok in s
                for tok in (
                    "\u2190",
                    "\u2194",
                    "(",
                    "[",
                    "=",
                    "<",
                    ">",
                    "\u2264",
                    "\u2265",
                    "\u2260",
                    " to ",
                    " down to ",
                    " in ",
                    "//",
                )
            ) or s.lower() in {"else", "repeat", "return", "halt"}:
                return True
            if in_pseudo_context and len(s) <= 90 and prose_hits <= 2:
                return True
    if in_pseudo_context and prose_hits <= 2 and not s.endswith((".", "?", "!")):
        if re.match(r"^[A-Z][A-Za-z0-9_]*\s*\([^)]*\)", s):
            return True
    return False


def is_diagram_noise(text: str) -> bool:
    """Detects orphaned single-character lines and flattened diagram node/edge label dumps."""
    s = text.strip()
    if not s:
        return True
    if GARBLED_SYMBOL_PATTERN.search(s):
        return True
    if len(s) <= 2 and not s[0].isdigit():
        return True
    if re.match(r"^[A-Za-z]\s*=\s*$", s):
        return True
    # Pure arrows/symbols with no alphanumeric content
    if not any(ch.isalnum() for ch in s):
        return True
    tokens = s.split()
    if len(tokens) >= 4:
        # Repeated identical short diagram tokens (e.g. "f(n/c^2) f(n/c^2)...", "n/8 n/8 n/8...")
        unique_ratio = len(set(tokens)) / float(len(tokens))
        avg_tok = sum(len(t) for t in tokens) / float(len(tokens))
        if len(tokens) >= 5 and unique_ratio <= 0.35 and avg_tok <= 10.0:
            return True
        # Numeric/fraction grid dumps (Snakes & Ladders, flow capacities, matrices)
        numeric_tokens = sum(
            1 for t in tokens if re.match(r"^[+\-]?\d+(?:[./]\d+)?$", t)
        )
        if len(tokens) >= 6 and (numeric_tokens / float(len(tokens))) >= 0.85:
            return True
        # Single-letter sequence dumps ("S O R T I N G E X A M P L", "U U C G A G C U U")
        single_letters = sum(1 for t in tokens if len(t) == 1 and t.isalpha())
        if len(tokens) >= 6 and (single_letters / float(len(tokens))) >= 0.80:
            return True
    return False


def count_prose_words(text: str) -> int:
    """Counts common English function words outside string literals, comments, and member expressions."""
    stripped = re.sub(r"//.*$", "", text)
    stripped = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', " ", stripped)
    count = 0
    length = len(stripped)
    for match in re.finditer(r"(?<![A-Za-z0-9_])([A-Za-z]+)(?![A-Za-z0-9_])", stripped):
        word = match.group(1).lower()
        if word in PROSE_STOPWORDS:
            start_index = match.start()
            end_index = match.end()
            if start_index > 0 and stripped[start_index - 1] == ".":
                continue
            if start_index >= 2 and stripped[start_index - 2 : start_index] in ("->", "::"):
                continue
            if end_index < length and stripped[end_index] in ("(", "[", "{"):
                continue
            if end_index + 1 < length and stripped[end_index : end_index + 2] in ("->", "::"):
                continue
            if (
                end_index + 1 < length
                and stripped[end_index] == "."
                and (stripped[end_index + 1].isalpha() or stripped[end_index + 1] == "_")
            ):
                continue
            count += 1
    return count


def is_sql_line(line: str, in_sql_context: bool = False) -> bool:
    """Detects SQL DDL/DML statements and continuation lines without matching prose/headings."""
    s = line.strip()
    if not s or len(s) > 220:
        return False
    if (
        GLOSSARY_DEFINITION_PATTERN.match(s)
        or WATERMARK_PATTERN.match(s)
        or CAPTION_PATTERN.match(s)
        or PRESSBOOKS_PIPE_CHROME_PATTERN.match(s)
        or LIST_ITEM_PATTERN.match(s)
        or SQL_PROSE_HEADING_REJECT.match(s)
    ):
        return False

    prose_hits = count_prose_words(s)

    if SQL_STARTER_PATTERN.match(s):
        if s.endswith(".") and prose_hits >= 3:
            return False
        if prose_hits >= 4:
            return False
        return True

    if SQL_COLUMN_DEF_PATTERN.match(s) and prose_hits <= 2 and not s.endswith("."):
        return True

    if SQL_SYNTAX_TEMPLATE_PATTERN.match(s):
        return True

    if SQL_CLAUSE_PATTERN.match(s):
        if prose_hits >= 4 or (s.endswith(".") and prose_hits >= 2):
            return False
        if in_sql_context:
            return True
        # Standalone uppercase SQL clause outside active context (e.g., FROM/WHERE/GROUP BY)
        if re.match(
            r"^\s*(?:FROM|WHERE|GROUP\s+BY|ORDER[Y]?\s+BY|HAVING|VALUES|INNER\s+JOIN|"
            r"LEFT(?:\s+OUTER)?\s+JOIN|RIGHT(?:\s+OUTER)?\s+JOIN|FULL(?:\s+OUTER)?\s+JOIN)\b",
            s,
        ):
            return prose_hits <= 2 and not s.endswith((".", "?", "!", ":"))
        return False

    if in_sql_context:
        if s in ("(", ")", ");", "),", "GO", "Go", "OR"):
            return True
        if SQL_VALUE_TUPLE_PATTERN.match(s):
            return True
        # Only accept UPPERCASE SQL logical continuations or tight expression continuations,
        # never prose sentences like "In this example..." or "And with DESC:".
        if s.endswith((".", "?", "!", ":")):
            return False
        if re.match(r"^\s*(?:AND|OR|NOT|ON|BETWEEN|LIKE|IN)\b", s) and prose_hits <= 2:
            return True
        if re.match(r"^\s*['\"(\[]", s) and prose_hits <= 2:
            return True
        if s.endswith((",", ");")) and prose_hits <= 1:
            return True
        if re.match(r"^\s*[A-Za-z_][A-Za-z0-9_]*\s*$", s) and s in ("ADD", "SET", "VALUES"):
            return True
    return False


def is_code_line(line: str, in_code_context: bool = False) -> bool:
    """Detects C/C++/CUDA/Python/Rust/SQL source lines while rejecting prose & Key Terms."""
    s = line.strip()
    if not s or len(s) > 220:
        return False

    if is_sql_line(s, in_sql_context=in_code_context):
        return True

    if s.startswith(("//", "/*", "*/")):
        return True

    if s.startswith("#"):
        return bool(
            re.match(
                r"^#(?:include|define|ifdef|ifndef|endif|pragma|undef|elif|else|if)(?:[\s<\"(]|$)",
                s,
            )
        )

    if s in {
        "{",
        "}",
        "};",
        "});",
        "public:",
        "private:",
        "protected:",
        "default:",
        "else",
        "else {",
        "} else {",
        "do {",
        "try {",
    }:
        return True
    if in_code_context and s in {");", "(", ")", "),"}:
        return True

    if (
        LIST_ITEM_PATTERN.match(s)
        or WATERMARK_PATTERN.match(s)
        or GLOSSARY_DEFINITION_PATTERN.match(s)
        or CAPTION_PATTERN.match(s)
        or PRESSBOOKS_PIPE_CHROME_PATTERN.match(s)
        or any(ch in MATH_UNICODE_EXCLUSION for ch in s)
    ):
        return False

    code_part = re.sub(r"\s*//.*$", "", s).rstrip()
    if not code_part:
        return True

    prose_words = count_prose_words(code_part)
    if prose_words >= 4:
        return False
    if prose_words >= 2 and code_part[-1] in ".?!":
        return False
    if "?;" in code_part or re.search(r"[A-Za-z]\s+[A-Z][a-z]+;\s+[A-Z][a-z]+", code_part):
        return False

    code_probe = re.sub(r"\bC\+\+(?:\d{2}|0x)?", "Cpp", code_part)
    if prose_words <= 2:
        strong_tokens = (
            "::", "<<", ">>", "++", "--", "!=", "==", "<=", ">=",
            "+=", "-=", "*=", "/=", "&&", "||", "nullptr", "sizeof(",
            "static_cast<", "reinterpret_cast<", "const_cast<", "dynamic_cast<",
            "template<", "template <", "std::", "printf(", "fprintf(",
            "va_start(", "va_arg(", "va_end(", "cout ", "cerr ", "cuda",
        )
        if any(tok in code_probe for tok in strong_tokens):
            if not re.match(r"^[A-Z][A-Za-z\s,]+\s*->\s*", code_probe):
                return True
        if re.search(r"[a-z_][a-zA-Z0-9_]*->[a-zA-Z_]", code_probe):
            return True

    has_syntax = any(c in code_part for c in "(){};=[]<>*&_:")
    has_lparen = "(" in code_part
    has_rparen = ")" in code_part
    has_brace = "{" in code_part or "}" in code_part

    starters = (
        "void ", "int ", "char ", "char*", "double ", "float ", "bool ",
        "long ", "short ", "unsigned ", "signed ", "const ", "static ",
        "extern ", "inline ", "virtual ", "constexpr ", "auto ", "struct ",
        "class ", "enum ", "union ", "typedef ", "using ", "namespace ",
        "return ", "return;", "if (", "if(", "else if", "for (", "for(",
        "while (", "while(", "switch (", "switch(", "case ", "catch (",
        "catch(", "throw ", "def ", "fn ", "func ", "function ", "vector<",
        "string ",
    )
    if prose_words <= 2 and has_syntax:
        for st in starters:
            if code_part.startswith(st):
                if st in ("func ", "function ") and not has_lparen:
                    continue
                return True

    if code_part.endswith(";") and prose_words <= 2 and len(code_part) >= 4:
        inner_code = code_part[:-1]
        has_inner_syntax = any(c in inner_code for c in "(){}=[]<>*&_:")
        if has_inner_syntax or (prose_words == 0 and len(code_part.split()) <= 3):
            return True
    if code_part.endswith("{") and prose_words <= 2 and has_syntax:
        return True
    if prose_words <= 1 and has_lparen and has_rparen and has_brace:
        return True
    if code_part.startswith("}") and prose_words <= 1:
        return True
    if prose_words <= 1 and re.match(r"^:\s*[A-Za-z_][A-Za-z0-9_:<>]*\s*[({]", code_part):
        return True
    if (
        prose_words == 0
        and "{" in code_part
        and "}" not in code_part
        and code_part.endswith((",", "{"))
        and re.match(r"^[A-Za-z_][A-Za-z0-9_:<>*&]*\s+[A-Za-z_][A-Za-z0-9_]*\s*\{", code_part)
    ):
        return True
    if (
        prose_words == 0
        and has_lparen
        and has_rparen
        and not code_part.endswith((".", "?", "!", ":"))
    ):
        header_match = re.match(
            r"^(?:(?:inline|static|virtual|explicit|constexpr|const|unsigned|signed|typename)\s+)*"
            r"([A-Za-z_][A-Za-z0-9_:<>]*[\s*&]+)"
            r"([A-Za-z_~][A-Za-z0-9_:<>~+\-*/%=!&|^\[\]]*)"
            r"\(([^;()]*)\)\s*(?:const|noexcept|override|final)?$",
            code_part,
        )
        if header_match:
            return_prefix = header_match.group(1)
            parameter_list = header_match.group(3).strip()
            has_type_cue = (
                any(ch in return_prefix for ch in "*&<>:")
                or not parameter_list
                or any(ch in parameter_list for ch in "*&,<>:=")
                or bool(
                    re.search(
                        r"\b(?:int|char|bool|double|float|long|short|void|const|auto|size_t|string|istream|ostream)\b",
                        parameter_list,
                    )
                )
                or bool(
                    re.match(
                        r"^[A-Za-z_][A-Za-z0-9_:<>]*[\s*&]+[A-Za-z_][A-Za-z0-9_]*$",
                        parameter_list,
                    )
                )
            )
            if has_type_cue:
                return True

    return False


def is_math_display(text: str) -> bool:
    """Detects standalone display equations to wrap in $$...$$."""
    stripped = text.strip()
    if (
        not stripped
        or len(stripped) < 4
        or len(stripped) > 220
        or stripped.startswith(("```", "|", "#", "![", "$$", "//"))
        or stripped.endswith(("=", "+", "\u00b7", "\u00d7", "\u2211", "\u220f", "\u222b", ","))
        or LIST_ITEM_PATTERN.match(stripped)
        or URL_TOKEN_PATTERN.match(stripped)
        or is_code_line(stripped)
        or is_pseudocode_line(stripped)
        or is_diagram_noise(stripped)
    ):
        return False
    if abs(stripped.count("(") - stripped.count(")")) >= 2:
        return False
    if abs(stripped.count("[") - stripped.count("]")) >= 2:
        return False

    probe = ANGLE_TEMPLATE_PATTERN.sub("ident", stripped)
    math_hits = sum(1 for ch in probe if ch in MATH_OPERATORS)
    if math_hits < 2:
        return False
    words = [w for w in probe.split() if any(ch.isalpha() for ch in w)]
    long_prose_words = sum(1 for w in words if len(re.sub(r"[^a-zA-Z]", "", w)) >= 5)
    if long_prose_words >= 5:
        return False
    alpha_count = sum(1 for ch in probe if ch.isalpha())
    return (math_hits / max(alpha_count, 1)) >= 0.18


def format_positioned_code(
    entries: Sequence[Optional[Tuple[float, str]]], body_size: float
) -> str:
    """Reconstructs clean 4-space block indentation from PDF line x-coordinates."""
    valid_entries = [entry for entry in entries if entry is not None]
    if not valid_entries:
        return "```\n```"

    non_comment = [x_value for x_value, text in valid_entries if not text.startswith("//")]
    base_x = min(non_comment) if non_comment else min(x_value for x_value, _ in valid_entries)
    positive_deltas = sorted(
        x_value - base_x
        for x_value, text in valid_entries
        if not text.startswith("//") and 4.0 <= (x_value - base_x) <= 42.0
    )
    if positive_deltas:
        smallest_delta = positive_deltas[0]
        first_tier = [delta for delta in positive_deltas if delta <= smallest_delta * 1.45]
        indent_step = statistics.median(first_tier)
    else:
        indent_step = max(body_size * 1.4, 12.0)

    formatted_lines: List[str] = []
    previous_level = 0
    for entry in entries:
        if entry is None:
            formatted_lines.append("")
            continue
        x_value, text = entry
        raw_level = int(round((x_value - base_x) / indent_step))
        if text.startswith("//") and raw_level > previous_level + 1:
            level = previous_level
        else:
            level = max(0, min(6, raw_level))
            previous_level = level
        formatted_lines.append(("    " * level) + text)
    return "```\n" + "\n".join(formatted_lines) + "\n```"


def merge_code_blocks(previous: str, following: str, blank_gap: bool = False) -> str:
    """Merges two adjacent fenced code blocks into a single contiguous fence."""
    prev_body = previous
    if prev_body.startswith("```\n"):
        prev_body = prev_body[4:]
    if prev_body.endswith("\n```"):
        prev_body = prev_body[:-4]

    next_body = following
    if next_body.startswith("```\n"):
        next_body = next_body[4:]
    if next_body.endswith("\n```"):
        next_body = next_body[:-4]

    sep = "\n\n" if blank_gap else "\n"
    return f"```\n{prev_body}{sep}{next_body}\n```"


def should_merge_prose_blocks(prev_text: str, next_text: str) -> bool:
    """Determines whether two adjacent prose blocks are a broken mid-sentence wrap."""
    if not prev_text or not next_text:
        return False
    if LIST_ITEM_PATTERN.match(next_text) or STRICT_FIGURE_CAPTION.match(prev_text):
        return False
    if GLOSSARY_DEFINITION_PATTERN.match(next_text):
        return False
    if next_text.startswith(("Key Terms", "Exercises", "NOTE:")):
        return False

    prev_r = prev_text.rstrip()
    if prev_r.endswith((".", "!", "?", ":", ";", '"', ")")):
        return False

    if next_text[0].islower() or next_text[0] in "'\"})":
        return True

    if prev_r.endswith((",", "+", "=", "(", "{", "[", "\u2192")):
        return True
    last_word = re.sub(r"[^A-Za-z]+$", "", prev_r.split()[-1]).lower()
    if last_word in CONTINUATION_END_WORDS:
        return True
    return False


# =========================================================================
# Layout Geometry & Clean Clipped Markdown Tables
# =========================================================================


def rectangle_overlap_ratio(
    inner: Tuple[float, float, float, float], outer: Tuple[float, float, float, float]
) -> float:
    """Returns fraction of inner rectangle area overlapping outer rectangle."""
    ix0 = max(inner[0], outer[0])
    iy0 = max(inner[1], outer[1])
    ix1 = min(inner[2], outer[2])
    iy1 = min(inner[3], outer[3])
    if ix1 <= ix0 or iy1 <= iy0:
        return 0.0
    inner_area = max((inner[2] - inner[0]) * (inner[3] - inner[1]), 1e-6)
    return ((ix1 - ix0) * (iy1 - iy0)) / inner_area


def sort_reading_order(items: List[PageItem], page_width: float) -> List[PageItem]:
    """Sorts page items using horizontal-band and vertical-gutter XY-cut."""
    if len(items) <= 1:
        return items

    sorted_y = sorted(items, key=lambda item: (item.bbox[1], item.bbox[0]))
    wide_threshold = 0.62 * page_width
    result: List[PageItem] = []
    band: List[PageItem] = []

    def flush_band(current_band: List[PageItem]) -> None:
        if len(current_band) <= 1:
            result.extend(current_band)
            return
        result.extend(sort_column_band(current_band, page_width))

    for item in sorted_y:
        width = item.bbox[2] - item.bbox[0]
        if width >= wide_threshold:
            flush_band(band)
            band = []
            result.append(item)
        else:
            band.append(item)

    flush_band(band)
    return result


def sort_column_band(items: List[PageItem], page_width: float) -> List[PageItem]:
    """Recursively splits multi-column bands along clear vertical gutters."""
    if len(items) <= 1:
        return items

    min_x = min(item.bbox[0] for item in items)
    max_x = max(item.bbox[2] for item in items)
    span = max_x - min_x
    if span < 0.35 * page_width:
        return sorted(items, key=lambda item: (item.bbox[1], item.bbox[0]))

    intervals = sorted((item.bbox[0], item.bbox[2]) for item in items)
    merged: List[List[float]] = []
    for x0, x1 in intervals:
        if not merged or x0 > merged[-1][1] + 2.0:
            merged.append([x0, x1])
        else:
            merged[-1][1] = max(merged[-1][1], x1)

    best_gap = 0.0
    split_x: Optional[float] = None
    for idx in range(len(merged) - 1):
        gap = merged[idx + 1][0] - merged[idx][1]
        mid = 0.5 * (merged[idx][1] + merged[idx + 1][0])
        if gap > best_gap and gap >= max(6.0, 0.015 * page_width):
            if min_x + 0.15 * span <= mid <= max_x - 0.15 * span:
                best_gap = gap
                split_x = mid

    if split_x is None:
        return sorted(items, key=lambda item: (item.bbox[1], item.bbox[0]))

    left = [item for item in items if 0.5 * (item.bbox[0] + item.bbox[2]) < split_x]
    right = [item for item in items if 0.5 * (item.bbox[0] + item.bbox[2]) >= split_x]
    if not left or not right:
        return sorted(items, key=lambda item: (item.bbox[1], item.bbox[0]))

    left_top = min(item.bbox[1] for item in left)
    left_bottom = max(item.bbox[3] for item in left)
    right_top = min(item.bbox[1] for item in right)
    right_bottom = max(item.bbox[3] for item in right)
    if min(left_bottom, right_bottom) <= max(left_top, right_top):
        return sorted(items, key=lambda item: (item.bbox[1], item.bbox[0]))

    return sort_column_band(left, page_width) + sort_column_band(right, page_width)


def extract_table_rows_clean(
    page: "pdf_engine.Page",
    table: object,
    dict_flags: int,
    body_size: float,
) -> List[List[str]]:
    """
    Extracts table cell text via clipped dict spans instead of PyMuPDF's table.extract(),
    preventing word-space loss, decimal reordering ('1030 .'), and multi-line interleaving.
    """
    rows_obj = getattr(table, "rows", None)
    if not rows_obj:
        raw_rows = table.extract() or []
        return [[(c or "") for c in row] for row in raw_rows]

    extracted: List[List[str]] = []
    for row in rows_obj:
        cells = getattr(row, "cells", None)
        if not cells:
            continue
        row_texts: List[str] = []
        for cell_bbox in cells:
            if cell_bbox is None:
                row_texts.append("")
                continue
            try:
                cx0, cy0, cx1, cy1 = (float(v) for v in cell_bbox)
                if cx1 <= cx0 or cy1 <= cy0:
                    row_texts.append("")
                    continue
                pad_x = min(0.5, (cx1 - cx0) * 0.05)
                pad_y = min(0.5, (cy1 - cy0) * 0.05)
                clip = pdf_engine.Rect(cx0 + pad_x, cy0 + pad_y, cx1 - pad_x, cy1 - pad_y)
                cdict = populate_rawdict_text(page.get_text("rawdict", clip=clip, flags=dict_flags))
                cell_lines: List[Tuple[float, float, str]] = []
                for blk in cdict.get("blocks", []):
                    if blk.get("type") != 0:
                        continue
                    for line in blk.get("lines", []):
                        norm_l, _, _, _, _ = join_line_spans(line.get("spans", []), body_size)
                        norm_l = " ".join(norm_l.split())
                        if norm_l:
                            lb = line["bbox"]
                            cell_lines.append((float(lb[1]), float(lb[0]), norm_l))
                cell_lines.sort(key=lambda item: (round(item[0], 1), item[1]))
                merged = ""
                for _, _, txt in cell_lines:
                    merged = dehyphenate_join(merged, txt) if merged else txt
                row_texts.append(merged)
            except Exception:
                row_texts.append("")
        extracted.append(row_texts)
    return extracted


def is_valid_table(
    rows: Sequence[Sequence[Optional[str]]],
    bbox: Tuple[float, float, float, float],
    page_height: float,
) -> bool:
    """Guards against find_tables() misclassifying prose, SQL code, or TOCs as tables."""
    non_empty_rows = [
        [cell.strip() for cell in row if cell and cell.strip()] for row in rows
    ]
    non_empty_rows = [row for row in non_empty_rows if row]
    if len(non_empty_rows) < 2:
        return False
    if (bbox[3] - bbox[1]) > 0.85 * page_height and len(non_empty_rows) <= 2:
        return False
    all_cells = [cell for row in non_empty_rows for cell in row]
    if not all_cells:
        return False

    multi_cell_rows = sum(1 for row in non_empty_rows if len(row) >= 2)
    if multi_cell_rows < 2:
        return False

    # Reject aligned SQL code blocks misread as tables (e.g., CREATE TABLE column lists)
    sql_like_rows = sum(
        1
        for row in non_empty_rows
        if is_sql_line(" ".join(row), in_sql_context=True)
        or any(
            re.search(r"\b(?:NOT\s+NULL|PRIMARY\s+KEY|CONSTRAINT|CREATE\s+TABLE|FOREIGN\s+KEY)\b", c, re.IGNORECASE)
            for c in row
        )
    )
    if (sql_like_rows / float(len(non_empty_rows))) >= 0.40:
        return False

    # Reject 2-column Table of Contents lists (title | page_number)
    if all(len(row) <= 2 for row in non_empty_rows):
        two_col = [row for row in non_empty_rows if len(row) == 2]
        if len(two_col) >= 3:
            page_num_right = sum(
                1
                for row in two_col
                if PAGE_NUMBER_PATTERN.match(row[1]) or ROMAN_PAGE_PATTERN.match(row[1])
            )
            toc_title_left = sum(
                1
                for row in two_col
                if re.match(
                    r"^(?:chapter|appendix|part|section|preface|about|versioning|acknowledg|index|glossary)\b",
                    row[0],
                    re.IGNORECASE,
                )
            )
            if (page_num_right / float(len(two_col))) >= 0.75 and toc_title_left >= 2:
                return False

    average_length = sum(len(cell) for cell in all_cells) / float(len(all_cells))
    return average_length <= 250.0


def format_markdown_table(rows: Sequence[Sequence[Optional[str]]]) -> str:
    """Serializes extracted table rows into a clean GFM pipe table."""
    cleaned_rows: List[List[str]] = []
    for row in rows:
        cells = [
            " ".join(normalize_unicode(cell or "").split()).replace("|", "\\|")
            for cell in row
        ]
        if any(cells):
            cleaned_rows.append(cells)

    if len(cleaned_rows) < 2:
        return ""
    col_count = max(len(row) for row in cleaned_rows)
    if col_count < 2:
        return ""

    padded = [row + [""] * (col_count - len(row)) for row in cleaned_rows]
    active_cols = [col for col in range(col_count) if any(row[col] for row in padded)]
    if len(active_cols) < 2:
        return ""
    compact_rows = [[row[col] for col in active_cols] for row in padded]

    header = "| " + " | ".join(compact_rows[0]) + " |"
    divider = "| " + " | ".join("---" for _ in active_cols) + " |"
    body = ["| " + " | ".join(row) + " |" for row in compact_rows[1:]]
    return "\n".join([header, divider] + body)


def extract_grid_tables(
    page: "pdf_engine.Page",
    drawings: Sequence[dict],
    existing_bboxes: Sequence[Tuple[float, float, float, float]],
    dict_flags: int,
    body_size: float,
    page_height: float,
) -> List[Tuple[Tuple[float, float, float, float], str]]:
    """Extracts narrow/filled-rule gridded tables missed by PyMuPDF find_tables()."""
    h_rules: List[Tuple[float, float, float]] = []
    v_rules: List[Tuple[float, float, float]] = []
    for drawing in drawings:
        rect = drawing.get("rect")
        if rect is None:
            continue
        x0, y0, x1, y1 = float(rect.x0), float(rect.y0), float(rect.x1), float(rect.y1)
        w, h = x1 - x0, y1 - y0
        if h <= 2.5 and w >= 40.0:
            h_rules.append((x0, x1, 0.5 * (y0 + y1)))
        elif w <= 2.5 and h >= 25.0:
            v_rules.append((0.5 * (x0 + x1), y0, y1))

    if len(h_rules) < 3 or len(v_rules) < 3 or len(h_rules) > 120 or len(v_rules) > 60:
        return []

    # Group vertical rules that share top/bottom y-span into candidate table grids
    v_groups: List[List[Tuple[float, float, float]]] = []
    for vx, vy0, vy1 in sorted(v_rules, key=lambda r: (r[1], r[0])):
        placed = False
        for grp in v_groups:
            if abs(vy0 - grp[0][1]) <= 4.0 and abs(vy1 - grp[0][2]) <= 4.0:
                grp.append((vx, vy0, vy1))
                placed = True
                break
        if not placed:
            v_groups.append([(vx, vy0, vy1)])

    found: List[Tuple[Tuple[float, float, float, float], str]] = []
    for grp in v_groups:
        xs = sorted({round(r[0], 1) for r in grp})
        if len(xs) < 3:
            continue
        gx0, gx1 = xs[0], xs[-1]
        gy0 = min(r[1] for r in grp)
        gy1 = max(r[2] for r in grp)
        grid_bbox = (gx0, gy0, gx1, gy1)
        if any(rectangle_overlap_ratio(grid_bbox, eb) >= 0.45 for eb in existing_bboxes):
            continue

        ys = sorted(
            {
                round(hy, 1)
                for hx0, hx1, hy in h_rules
                if hx0 <= gx0 + 5.0 and hx1 >= gx1 - 5.0 and gy0 - 4.0 <= hy <= gy1 + 4.0
            }
        )
        if len(ys) < 3:
            continue

        rows: List[List[str]] = []
        for r_idx in range(len(ys) - 1):
            ry0, ry1 = ys[r_idx], ys[r_idx + 1]
            if ry1 - ry0 < 5.0:
                continue
            row_cells: List[str] = []
            for c_idx in range(len(xs) - 1):
                cx0, cx1 = xs[c_idx], xs[c_idx + 1]
                if cx1 - cx0 < 5.0:
                    row_cells.append("")
                    continue
                try:
                    clip = pdf_engine.Rect(cx0 + 0.5, ry0 + 0.5, cx1 - 0.5, ry1 - 0.5)
                    cdict = populate_rawdict_text(
                        page.get_text("rawdict", clip=clip, flags=dict_flags)
                    )
                    parts: List[str] = []
                    for blk in cdict.get("blocks", []):
                        if blk.get("type") != 0:
                            continue
                        for ln in blk.get("lines", []):
                            norm_l, _, _, _, _ = join_line_spans(ln.get("spans", []), body_size)
                            cleaned_c = " ".join(norm_l.split())
                            if cleaned_c:
                                parts.append(cleaned_c)
                    row_cells.append(" ".join(parts))
                except Exception:
                    row_cells.append("")
            rows.append(row_cells)

        if is_valid_table(rows, grid_bbox, page_height):
            md_table = format_markdown_table(rows)
            if md_table:
                found.append((grid_bbox, md_table))
    return found


# =========================================================================
# Vision Pipeline & PNG Filtering
# =========================================================================


def compute_shannon_entropy(gray_image: "Image.Image") -> float:
    """Computes grayscale Shannon entropy from a Pillow L-mode image."""
    hist = gray_image.histogram()
    total = sum(hist)
    if total == 0:
        return 0.0
    entropy = 0.0
    for count in hist:
        if count > 0:
            prob = count / total
            entropy -= prob * math.log2(prob)
    return entropy


def compute_difference_hash(gray_image: "Image.Image") -> int:
    """Computes a 64-bit perceptual difference hash (dHash) via Pillow."""
    resample = getattr(getattr(Image, "Resampling", Image), "BILINEAR", 2)
    small = gray_image.resize((9, 8), resample)
    pixels = small.tobytes()
    bits = 0
    for row in range(8):
        offset = row * 9
        for col in range(8):
            bits = (bits << 1) | (1 if pixels[offset + col] > pixels[offset + col + 1] else 0)
    return bits


def hamming_distance(left_hash: int, right_hash: int) -> int:
    """Returns bit-level Hamming distance between two 64-bit hashes."""
    return (left_hash ^ right_hash).bit_count()


def save_filtered_png(
    raw_bytes: bytes,
    target_path: Path,
    document_dhashes: List[int],
    corpus_state: CorpusState,
    image_digests: Set[str],
    enable_dedup: bool = True,
    minimum_size: int = MIN_IMAGE_SIZE,
) -> str:
    """Filters low-signal/duplicate images and writes PNG. Returns saved|rejected|decode_error."""
    png_path = target_path.with_suffix(".png")

    if HAVE_PIL:
        try:
            with Image.open(io.BytesIO(raw_bytes)) as opened:
                width, height = opened.size
                if width < minimum_size or height < minimum_size:
                    return "rejected"
                if width * height < MIN_IMAGE_AREA:
                    return "rejected"
                aspect = max(width / max(height, 1), height / max(width, 1))
                if aspect > MAX_ASPECT_RATIO:
                    return "rejected"

                if opened.mode in ("RGBA", "LA") or (
                    opened.mode == "P" and "transparency" in opened.info
                ):
                    rgba = opened.convert("RGBA")
                    background = Image.new("RGB", rgba.size, (255, 255, 255))
                    background.paste(rgba, mask=rgba.getchannel("A"))
                    rgb_image = background
                else:
                    rgb_image = opened.convert("RGB")
        except Exception:
            return "decode_error"

        try:
            gray = rgb_image.convert("L")
            if compute_shannon_entropy(gray) < MIN_IMAGE_ENTROPY:
                return "rejected"
            if ImageStat.Stat(gray).stddev[0] < MIN_IMAGE_DEVIATION:
                return "rejected"

            pixel_digest = hashlib.sha256(rgb_image.tobytes()).hexdigest()
            if pixel_digest in image_digests:
                return "rejected"
            if corpus_state.image_doc_counts[pixel_digest] >= CORPUS_LOGO_DOCUMENTS:
                return "rejected"

            dhash = compute_difference_hash(gray)
            if any(hamming_distance(dhash, prev) <= 4 for prev in document_dhashes):
                return "rejected"
            if enable_dedup and any(
                hamming_distance(dhash, prev) <= 2 for prev in corpus_state.corpus_dhashes
            ):
                return "rejected"

            longest = max(rgb_image.size)
            if longest > MAX_IMAGE_EDGE:
                scale = MAX_IMAGE_EDGE / float(longest)
                new_size = (
                    max(1, int(round(rgb_image.width * scale))),
                    max(1, int(round(rgb_image.height * scale))),
                )
                lanczos = getattr(getattr(Image, "Resampling", Image), "LANCZOS", 1)
                rgb_image = rgb_image.resize(new_size, lanczos)

            rgb_image.save(png_path, format="PNG", optimize=True)
            document_dhashes.append(dhash)
            image_digests.add(pixel_digest)
            return "saved"
        except Exception:
            return "decode_error"

    if HAVE_PYMUPDF:
        try:
            pixmap = pdf_engine.Pixmap(raw_bytes)
            if (
                pixmap.width < minimum_size
                or pixmap.height < minimum_size
                or (pixmap.width * pixmap.height < MIN_IMAGE_AREA)
            ):
                return "rejected"
            if (
                max(pixmap.width / max(pixmap.height, 1), pixmap.height / max(pixmap.width, 1))
                > MAX_ASPECT_RATIO
            ):
                return "rejected"
            if pixmap.n - pixmap.alpha >= 4:
                pixmap = pdf_engine.Pixmap(pdf_engine.csRGB, pixmap)
            pixmap.save(str(png_path))
            return "saved"
        except Exception:
            return "decode_error"

    return "decode_error"


def find_nearest_caption(
    fig_bbox: Tuple[float, float, float, float],
    text_candidates: Sequence[Tuple[Tuple[float, float, float, float], str]],
) -> str:
    """Finds the closest Figure/Diagram/Table caption near an image bbox."""
    best_dist = 85.0
    best_caption = ""
    fx0, fy0, fx1, fy1 = fig_bbox

    for tb, text in text_candidates:
        first_line = text.splitlines()[0].strip() if text else ""
        if not first_line or not CAPTION_PATTERN.match(first_line):
            continue
        horiz_overlap = min(fx1, tb[2]) - max(fx0, tb[0])
        if horiz_overlap < -40.0:
            continue
        if tb[1] >= fy1 - 10.0:
            dist = abs(tb[1] - fy1)
        elif tb[3] <= fy0 + 10.0:
            dist = abs(fy0 - tb[3])
        else:
            continue
        if dist < best_dist:
            best_dist = dist
            caption = " ".join(text.split())[:180]
            best_caption = caption.replace("[", "(").replace("]", ")")

    return best_caption


def cluster_vector_drawings(
    page: "pdf_engine.Page",
    excluded_bboxes: Sequence[Tuple[float, float, float, float]],
    text_bboxes: Sequence[Tuple[float, float, float, float]],
) -> List[Tuple[float, float, float, float]]:
    """Clusters vector paths on a page into candidate diagram/chart bounding boxes."""
    page_rect = page.rect
    page_width = max(float(page_rect.width), 1.0)
    page_height = max(float(page_rect.height), 1.0)
    page_area = page_width * page_height

    raw_rects: List[Tuple[float, float, float, float]] = []
    try:
        drawings = page.get_drawings()
    except Exception:
        return []

    for drawing in drawings:
        rect = drawing.get("rect")
        if rect is None:
            continue
        x0, y0, x1, y1 = float(rect.x0), float(rect.y0), float(rect.x1), float(rect.y1)
        width, height = x1 - x0, y1 - y0
        if width <= 0.5 and height <= 0.5:
            continue
        if (width * height) > 0.82 * page_area:
            continue
        if y1 < 0.08 * page_height or y0 > 0.92 * page_height:
            continue
        candidate = (x0, y0, x1, y1)
        if any(rectangle_overlap_ratio(candidate, excluded) >= 0.5 for excluded in excluded_bboxes):
            continue
        raw_rects.append(candidate)

    if len(raw_rects) < 6:
        return []

    half_margin = 6.0
    grid_step = 16.0
    parent = list(range(len(raw_rects)))

    def find_root(idx: int) -> int:
        while parent[idx] != idx:
            parent[idx] = parent[parent[idx]]
            idx = parent[idx]
        return idx

    def union_nodes(left_idx: int, right_idx: int) -> None:
        left_root, right_root = find_root(left_idx), find_root(right_idx)
        if left_root != right_root:
            parent[right_root] = left_root

    cell_owner: Dict[Tuple[int, int], int] = {}
    for idx, (x0, y0, x1, y1) in enumerate(raw_rects):
        gx0 = int(math.floor((x0 - half_margin) / grid_step))
        gx1 = int(math.floor((x1 + half_margin) / grid_step))
        gy0 = int(math.floor((y0 - half_margin) / grid_step))
        gy1 = int(math.floor((y1 + half_margin) / grid_step))
        for gx in range(gx0, gx1 + 1):
            for gy in range(gy0, gy1 + 1):
                cell = (gx, gy)
                owner = cell_owner.get(cell)
                if owner is None:
                    cell_owner[cell] = idx
                else:
                    union_nodes(owner, idx)

    groups: Dict[int, List[Tuple[float, float, float, float]]] = defaultdict(list)
    for idx, rect in enumerate(raw_rects):
        groups[find_root(idx)].append(rect)

    clusters: List[Tuple[float, float, float, float]] = []
    for rects in groups.values():
        if len(rects) < 6:
            continue
        cx0 = max(0.0, min(r[0] for r in rects) - 4.0)
        cy0 = max(0.0, min(r[1] for r in rects) - 4.0)
        cx1 = min(page_width, max(r[2] for r in rects) + 4.0)
        cy1 = min(page_height, max(r[3] for r in rects) + 4.0)
        cluster_width, cluster_height = cx1 - cx0, cy1 - cy0
        area = cluster_width * cluster_height
        if cluster_width < 80.0 or cluster_height < 60.0 or area > 0.80 * page_area:
            continue
        if (
            max(cluster_width / max(cluster_height, 1.0), cluster_height / max(cluster_width, 1.0))
            > 6.0
        ):
            continue
        cluster_rect = (cx0, cy0, cx1, cy1)
        if any(
            rectangle_overlap_ratio(cluster_rect, excluded) >= 0.45 for excluded in excluded_bboxes
        ):
            continue
        text_area = 0.0
        for text_box in text_bboxes:
            overlap = rectangle_overlap_ratio(text_box, cluster_rect)
            if overlap > 0.2:
                text_area += (text_box[2] - text_box[0]) * (text_box[3] - text_box[1]) * overlap
        if (text_area / max(area, 1.0)) > 0.55:
            continue
        clusters.append(cluster_rect)

    return clusters


# =========================================================================
# Line Assembly, Prose Cleaning & Heading Guards
# =========================================================================


def find_footnote_boundary(
    drawings: Sequence[dict],
    text_blocks: Sequence[dict],
    page_width: float,
    page_height: float,
    body_size: float,
) -> Optional[float]:
    """Detects a standard bottom-of-page footnote separator rule above small-font footnotes."""
    candidate_ys: List[float] = []
    for drawing in drawings:
        rect = drawing.get("rect")
        if rect is None:
            continue
        x0, y0, x1, y1 = float(rect.x0), float(rect.y0), float(rect.x1), float(rect.y1)
        w, h = x1 - x0, y1 - y0
        if (
            h <= 2.5
            and 0.12 * page_width <= w <= 0.55 * page_width
            and x0 <= 0.25 * page_width
            and 0.50 * page_height <= y0 <= 0.90 * page_height
        ):
            candidate_ys.append(y0)

    if not candidate_ys:
        return None

    for rule_y in sorted(candidate_ys, reverse=True):
        below_small = False
        for blk in text_blocks:
            bb = blk["bbox"]
            if bb[1] < rule_y - 2.0 or bb[1] >= 0.92 * page_height:
                continue
            sizes = [
                float(s.get("size", body_size))
                for ln in blk.get("lines", [])
                for s in ln.get("spans", [])
                if s.get("text", "").strip() and not is_diagram_font(str(s.get("font", "")))
            ]
            if sizes and statistics.median(sizes) <= body_size * 0.88:
                below_small = True
                break
        if below_small:
            return rule_y - 2.0
    return None


def find_framed_boxes(
    drawings: Sequence[dict], page_width: float, page_height: float
) -> List[Tuple[float, float, float, float]]:
    """Extracts framed rectangular boxes from page vector drawings (for pseudocode detection)."""
    page_area = max(page_width * page_height, 1.0)
    boxes: List[Tuple[float, float, float, float]] = []
    hlines: List[Tuple[float, float, float]] = []
    vlines: List[Tuple[float, float, float]] = []

    for drawing in drawings:
        rect = drawing.get("rect")
        if rect is None:
            continue
        x0, y0, x1, y1 = float(rect.x0), float(rect.y0), float(rect.x1), float(rect.y1)
        w, h = x1 - x0, y1 - y0
        if y1 < 0.08 * page_height or y0 > 0.92 * page_height:
            continue
        if w >= 70.0 and h >= 28.0 and (w * h) <= 0.72 * page_area:
            boxes.append((x0, y0, x1, y1))
        elif h <= 2.5 and w >= 70.0:
            hlines.append((x0, x1, 0.5 * (y0 + y1)))
        elif w <= 2.5 and h >= 28.0:
            vlines.append((0.5 * (x0 + x1), y0, y1))

    # Pair matching left/right vertical borders and top/bottom horizontal borders (bounded O(1))
    if len(vlines) <= 60 and len(hlines) <= 80:
        for idx_l, (lx, ly0, ly1) in enumerate(vlines):
            for rx, ry0, ry1 in vlines[idx_l + 1 :]:
                if rx - lx < 70.0:
                    continue
                if abs(ly0 - ry0) <= 4.0 and abs(ly1 - ry1) <= 4.0:
                    top_y, bot_y = min(ly0, ry0), max(ly1, ry1)
                    has_top = any(
                        abs(hy - top_y) <= 4.0 and hx0 <= lx + 4.0 and hx1 >= rx - 4.0
                        for hx0, hx1, hy in hlines
                    )
                    has_bot = any(
                        abs(hy - bot_y) <= 4.0 and hx0 <= lx + 4.0 and hx1 >= rx - 4.0
                        for hx0, hx1, hy in hlines
                    )
                    if has_top and has_bot and ((rx - lx) * (bot_y - top_y)) <= 0.72 * page_area:
                        boxes.append((lx, top_y, rx, bot_y))

    # Deduplicate near-identical boxes (cap to prevent quadratic blowup on dense vector grids)
    if len(boxes) > 60:
        boxes = sorted(
            boxes, key=lambda r: (r[2] - r[0]) * (r[3] - r[1]), reverse=True
        )[:60]
    unique_boxes: List[Tuple[float, float, float, float]] = []
    for box in sorted(boxes, key=lambda r: (r[1], r[0], -(r[2] - r[0]) * (r[3] - r[1]))):
        if any(
            rectangle_overlap_ratio(box, prev) >= 0.85
            and rectangle_overlap_ratio(prev, box) >= 0.85
            for prev in unique_boxes
        ):
            continue
        unique_boxes.append(box)
    return unique_boxes


def build_pseudocode_item(
    box_bbox: Tuple[float, float, float, float],
    text_blocks: Sequence[dict],
    body_size: float,
) -> Optional[PageItem]:
    """Builds a single indented fenced code item if a framed box contains algorithmic pseudocode."""
    raw_lines: List[Tuple[float, float, float, str]] = []
    for blk in text_blocks:
        bb = tuple(float(v) for v in blk["bbox"])
        if rectangle_overlap_ratio(bb, box_bbox) < 0.60:
            continue
        for ln in blk.get("lines", []):
            lb = tuple(float(v) for v in ln["bbox"])
            norm_line, _, _, _, _ = join_line_spans(ln.get("spans", []), body_size)
            stripped = norm_line.strip()
            if stripped and not GARBLED_SYMBOL_PATTERN.search(stripped):
                raw_lines.append((lb[1], lb[0], lb[3], stripped))

    if len(raw_lines) < 2:
        return None

    # Merge fragments on the same visual row (e.g. inline fractions or comments)
    raw_lines.sort(key=lambda item: (round(item[0], 1), item[1]))
    merged_rows: List[Tuple[float, float, str]] = []
    for y0, x0, y1, txt in raw_lines:
        if merged_rows and abs(y0 - merged_rows[-1][0]) <= body_size * 0.45:
            prev_y, prev_x, prev_txt = merged_rows[-1]
            merged_rows[-1] = (prev_y, min(prev_x, x0), f"{prev_txt} {txt}")
        else:
            merged_rows.append((y0, x0, txt))

    pseudo_hits = 0
    has_sig = False
    for _, _, txt in merged_rows:
        if PSEUDOCODE_SIGNATURE.match(txt):
            has_sig = True
            pseudo_hits += 1
        elif is_pseudocode_line(txt, in_pseudo_context=True):
            pseudo_hits += 1

    if not has_sig and pseudo_hits < max(2, int(len(merged_rows) * 0.50)):
        return None
    if (pseudo_hits / float(len(merged_rows))) < 0.40:
        return None

    min_x = min(row[1] for row in merged_rows)
    indent_unit = max(body_size * 0.85, 8.0)
    indented_lines: List[str] = []
    for _, x0, txt in merged_rows:
        level = max(0, min(8, int(round((x0 - min_x) / indent_unit))))
        indented_lines.append(("  " * level) + txt)

    return PageItem(
        bbox=box_bbox,
        kind="code",
        content="```\n" + "\n".join(indented_lines) + "\n```",
        raw_lines=indented_lines,
    )


def extract_span_text(span: dict, next_span: Optional[dict] = None) -> str:
    """Extracts span text while dropping troff/PostScript backspaced micro-kerning spaces."""
    characters = span.get("chars")
    if not characters:
        return str(span.get("text", ""))

    font_size = max(float(span.get("size", 10.0)), 1.0)
    total = len(characters)
    kept: List[str] = []
    for index, current in enumerate(characters):
        glyph = str(current.get("c", ""))
        if glyph == " " and index > 0:
            previous = characters[index - 1]
            previous_glyph = str(previous.get("c", ""))
            if not previous_glyph.isspace():
                following: Optional[dict] = None
                if index + 1 < total:
                    following = characters[index + 1]
                elif next_span is not None:
                    next_characters = next_span.get("chars")
                    if next_characters:
                        following = next_characters[0]
                if following is not None:
                    following_glyph = str(following.get("c", ""))
                    if following_glyph and not following_glyph.isspace():
                        previous_right = float(previous["bbox"][2])
                        space_right = float(current["bbox"][2])
                        following_left = float(following["bbox"][0])
                        if (
                            following_left < space_right - 0.16 * font_size
                            and (following_left - previous_right) < 0.08 * font_size
                        ):
                            continue
        kept.append(glyph)
    return "".join(kept)


def populate_rawdict_text(page_dictionary: dict) -> dict:
    """Converts rawdict character arrays into de-kerned span text strings and releases char dicts."""
    for block in page_dictionary.get("blocks", []):
        if block.get("type") != 0:
            continue
        for line in block.get("lines", []):
            spans = line.get("spans", [])
            span_count = len(spans)
            resolved: List[str] = []
            for index, span in enumerate(spans):
                if "chars" not in span:
                    resolved.append(str(span.get("text", "")))
                    continue
                next_span: Optional[dict] = None
                for lookahead in range(index + 1, span_count):
                    candidate = spans[lookahead]
                    if not is_diagram_font(str(candidate.get("font", ""))):
                        next_span = candidate
                        break
                resolved.append(extract_span_text(span, next_span))
            for span, text_value in zip(spans, resolved):
                span["text"] = text_value
                span.pop("chars", None)
    return page_dictionary


def join_line_spans(
    spans: Sequence[dict], body_size: float
) -> Tuple[str, float, bool, bool, bool]:
    """
    Joins PyMuPDF spans on a single line while preserving true word boundaries across
    font/style switches, translating TeX math/symbol fonts, folding overprinted underdots,
    and stripping inline superscript footnote markers.

    Returns: (normalized_line, avg_size, is_mono, is_bold, starts_with_bold_term)
    """
    parts: List[str] = []
    prev_bbox: Optional[Tuple[float, float, float, float]] = None
    prev_size = body_size
    prev_style: Optional[Tuple[bool, bool, bool]] = None
    prev_text = ""

    total_chars = 0
    mono_chars = 0
    bold_chars = 0
    size_acc = 0.0
    starts_with_bold_term = False
    first_nonempty_checked = False

    for span in spans:
        font_name = str(span.get("font", ""))
        if is_diagram_font(font_name):
            continue
        stext = translate_math_span(font_name, span.get("text", ""))
        if not stext:
            continue

        sz = float(span.get("size", body_size))
        fl = int(span.get("flags", 0))
        is_mono = is_monospace_span(font_name, fl)
        is_bold = bool((fl & 16) or ("bold" in font_name.lower()))
        is_italic = bool(
            (fl & 2) or ("italic" in font_name.lower()) or ("oblique" in font_name.lower())
        )
        cur_style = (is_bold, is_italic, is_mono)
        sbbox = tuple(float(v) for v in span.get("bbox", (0.0, 0.0, 0.0, 0.0)))

        # Strip inline superscript footnote markers (e.g. "words.24 We", "notation, 9 the")
        stripped_tok = stext.strip()
        if (
            parts
            and prev_bbox is not None
            and stripped_tok.isdigit()
            and len(stripped_tok) <= 3
            and sz <= body_size * 0.78
            and prev_size >= body_size * 0.85
            and sbbox[3] < prev_bbox[3] - 0.15 * prev_size
            and not is_mono
        ):
            prev_r = prev_text.rstrip()
            after_punct = bool(prev_r) and prev_r[-1] in ".,;:?!'\"\u201d\u2019\u2014"
            after_long_word = bool(re.search(r"[a-z]{4,}$", prev_r)) and not (
                prev_style and prev_style[1]
            )
            if after_punct or after_long_word:
                continue

        if not first_nonempty_checked and stripped_tok:
            first_nonempty_checked = True
            if is_bold and ":" in stext and not stripped_tok.startswith(":"):
                starts_with_bold_term = True

        # Fold TeX overprinted underdot spans (e.g. "h." + "ammad" -> "ḥammad", "s." + "ifr" -> "ṣifr")
        if (
            parts
            and prev_bbox is not None
            and not is_mono
            and stext[0].islower()
            and len(prev_text.strip()) == 2
            and prev_text.strip()[0].isalpha()
            and prev_text.endswith(".")
            and (prev_bbox[2] - prev_bbox[0]) < 0.85 * prev_size
            and (sbbox[0] - prev_bbox[2]) < 0.08 * max(min(prev_size, sz), 1.0)
        ):
            parts[-1] = parts[-1][:-1] + "\u0323"
            prev_text = parts[-1]

        if prev_text and not prev_text[-1].isspace() and not stext[0].isspace():
            min_sz = max(min(prev_size, sz), 1.0)
            gap = (sbbox[0] - prev_bbox[2]) if prev_bbox is not None else 0.0
            style_changed = prev_style is not None and cur_style != prev_style
            need_space = False

            if gap >= 0.14 * min_sz:
                need_space = True
            elif (
                prev_text.strip().isdigit()
                and prev_size <= body_size * 0.72
                and sz >= body_size * 0.80
                and len(parts) == 1
            ):
                need_space = True
            elif prev_text[-1] in ":;," and stext[0].isalnum() and gap >= -0.10 * min_sz:
                need_space = True
            elif style_changed and gap >= -0.10 * min_sz:
                if (prev_text[-1].isalnum() or prev_text[-1] in ")]") and stext[0].isalnum():
                    # Avoid splitting single-letter drop-caps (bold 'A' + regular 'lgorithm')
                    # or mid-word style switches ('s' + 'tructured', 'element' + 's', 'statemen' + 't')
                    prev_word = re.findall(r"[A-Za-z0-9]+$", prev_text)
                    is_drop_cap = (
                        bool(prev_word)
                        and len(prev_word[0]) == 1
                        and prev_word[0].isupper()
                        and stext[0].islower()
                    )
                    is_midword_split = gap < 0.08 * min_sz and (
                        (
                            bool(re.search(r"(?:^|\s)[a-z]$", prev_text))
                            and stext[0].islower()
                        )
                        or (
                            prev_text[-1].islower()
                            and bool(
                                re.match(
                                    r"^(?:[a-z]|es|ed|ing|er|ly)(?:[^A-Za-z]|$)", stext
                                )
                            )
                        )
                    )
                    if not is_drop_cap and not is_midword_split:
                        need_space = True

            if need_space:
                parts.append(" ")

        parts.append(stext)
        prev_text = stext
        prev_bbox = sbbox
        prev_size = sz
        prev_style = cur_style

        if stripped_tok:
            cnt = len(stripped_tok)
            total_chars += cnt
            size_acc += sz * cnt
            if is_mono:
                mono_chars += cnt
            if is_bold:
                bold_chars += cnt

    norm_line = normalize_unicode("".join(parts))
    avg_size = (size_acc / total_chars) if total_chars > 0 else body_size
    line_is_mono = (total_chars > 0) and (mono_chars / total_chars >= 0.70)
    line_is_bold = (total_chars > 0) and (bold_chars / total_chars >= 0.75)
    return norm_line, avg_size, line_is_mono, line_is_bold, starts_with_bold_term


def clean_prose_line(line: str) -> str:
    """Strips boilerplate, Pressbooks pipe footers, TOC leaders, and corrupted noise tokens."""
    text = normalize_unicode(line)
    text = FILL_BLANK_UNDERSCORE_PATTERN.sub("[blank]", text)
    text = BULLET_LEADER_RUN_PATTERN.sub(" ", text)
    text = " ".join(text.split())
    if not text:
        return ""
    if PRESSBOOKS_PIPE_CHROME_PATTERN.match(text):
        return ""
    if TOC_LEADER_PATTERN.search(text):
        return ""
    if WATERMARK_PATTERN.match(text):
        return ""
    if PURE_JUNK_RUN_PATTERN.match(text):
        return ""

    text = REPEATED_LETTER_NOISE_PATTERN.sub("", text)
    text = " ".join(text.split())
    if not text:
        return ""

    # Repair missing space after colon between words (skips URLs, C++ ::, and ratios like 1:M)
    tokens = text.split()
    fixed_tokens: List[str] = []
    for tok in tokens:
        if len(tok) > 45 and not URL_TOKEN_PATTERN.match(tok):
            continue
        if URL_TOKEN_PATTERN.match(tok) or "::" in tok:
            fixed_tokens.append(tok)
        else:
            fixed_tokens.append(PROSE_COLON_SPACE_PATTERN.sub(": ", tok))
    if not fixed_tokens:
        return ""
    result = " ".join(fixed_tokens)
    if result.startswith(("\u2022 ", "\u25cf ", "\u25aa ")):
        return "- " + result[2:]
    if result.startswith("\u25e6 "):
        return "  - " + result[2:]
    return result


def split_inline_bullets(text: str) -> List[str]:
    """Splits inline '•' bullet runs onto separate '- ' Markdown list items."""
    if "\u2022" not in text:
        return [text]
    stripped = text.strip()
    if stripped.startswith("\u2022 "):
        stripped = "- " + stripped[2:].strip()
    if "\u2022" not in stripped:
        return [stripped]

    parts = INLINE_BULLET_PATTERN.split(stripped)
    if len(parts) <= 1:
        return [stripped]

    lead = parts[0].strip()
    should_split = (
        len(parts) >= 3
        or lead.startswith("- ")
        or lead.endswith((":", "?", "."))
        or bool(parts[1].strip() and parts[1].strip()[0].isupper())
    )
    if not should_split:
        return [stripped]

    items: List[str] = []
    if lead and lead != "\u2022":
        items.append(lead)
    for segment in parts[1:]:
        cleaned_segment = segment.strip()
        if cleaned_segment:
            items.append(f"- {cleaned_segment}")
    return items or [stripped]


def merge_row_records(
    records: Sequence[Tuple[Tuple[float, float, float, float], str, float, bool, bool, bool]],
) -> List[Tuple[Tuple[float, float, float, float], str, float, bool, bool, bool]]:
    """Merges horizontal fragments sharing the same visual baseline (markers, trailing comments)."""
    merged: List[Tuple[Tuple[float, float, float, float], str, float, bool, bool, bool]] = []
    for box, text_line, average_size, is_mono, is_bold, starts_bold_term in records:
        if merged:
            prev_box, prev_line, prev_size, prev_mono, prev_bold, prev_term = merged[-1]
            vertical_delta = abs(box[1] - prev_box[1])
            row_tolerance = max(2.5, 0.28 * min(prev_size, average_size))
            horizontal_gap = box[0] - prev_box[2]
            left_trimmed = prev_line.strip()
            right_trimmed = text_line.strip()
            is_trailing_comment = right_trimmed.startswith(("//", "/*"))
            can_join_row = (
                vertical_delta <= row_tolerance
                and horizontal_gap >= -2.0
                and (
                    (STANDALONE_MARKER_PATTERN.match(left_trimmed) and horizontal_gap <= 36.0)
                    or (is_trailing_comment and horizontal_gap <= 240.0)
                    or horizontal_gap <= 18.0
                )
            )
            if can_join_row:
                combined_box = (
                    min(prev_box[0], box[0]),
                    min(prev_box[1], box[1]),
                    max(prev_box[2], box[2]),
                    max(prev_box[3], box[3]),
                )
                combined_line = f"{prev_line.rstrip()} {text_line.lstrip()}"
                left_weight = max(len(left_trimmed), 1)
                right_weight = max(len(right_trimmed), 1)
                combined_size = (
                    prev_size * left_weight + average_size * right_weight
                ) / float(left_weight + right_weight)
                combined_mono = (
                    prev_mono if is_trailing_comment else (prev_mono and is_mono)
                )
                merged[-1] = (
                    combined_box,
                    combined_line,
                    combined_size,
                    combined_mono,
                    prev_bold and is_bold,
                    prev_term,
                )
                continue
        merged.append((box, text_line, average_size, is_mono, is_bold, starts_bold_term))
    return merged


# =========================================================================
# PDF Extraction (PyMuPDF & pypdf fallback)
# =========================================================================


def extract_pdf_pymupdf(
    pdf_path: Path,
    stem: str,
    images_dir: Path,
    md_dir: Path,
    extract_images: bool,
    capture_vectors: bool,
    enable_dedup: bool,
    corpus_state: CorpusState,
    keep_boilerplate: bool = False,
) -> ExtractedDocument:
    """Layout-aware PDF extraction using PyMuPDF dict blocks, clipped tables, and vector figures."""
    try:
        doc = pdf_engine.open(str(pdf_path))
    except Exception as exc:
        print(f"  [!] Failed to open {pdf_path.name}: {exc}", file=sys.stderr)
        return ExtractedDocument("pdf", 0, [], 0)

    total_pages = len(doc)
    dict_flags = getattr(pdf_engine, "TEXTFLAGS_DICT", 199) & ~getattr(
        pdf_engine, "TEXT_PRESERVE_IMAGES", 4
    )
    font_size_weights: Counter = Counter()
    chrome_counts: Counter = Counter()
    byline_counts: Counter = Counter()
    xref_page_map: Dict[int, Set[int]] = defaultdict(set)
    even_margins: List[float] = []
    odd_margins: List[float] = []
    total_corrupt = 0
    total_raw = 0
    scanned_pages = 0

    try:
        # Pass 1: Stream pages for body font size, running headers/footers, and logo xrefs
        for page_idx in range(total_pages):
            try:
                page = doc[page_idx]
                page_w = max(float(page.rect.width), 1.0)
                page_h = max(float(page.rect.height), 1.0)
                pdict = page.get_text("dict", flags=dict_flags)

                page_seen_chrome: Set[Tuple[str, str]] = set()
                page_seen_bylines: Set[str] = set()
                wide_lefts: List[float] = []
                for block in pdict.get("blocks", []):
                    if block.get("type") != 0:
                        continue
                    bx0, by0, bx1, by1 = block["bbox"]
                    if (
                        (bx1 - bx0) >= 0.50 * page_w
                        and by0 > 0.10 * page_h
                        and by1 < 0.90 * page_h
                    ):
                        wide_lefts.append(float(bx0))
                    block_texts: List[str] = []
                    for line in block.get("lines", []):
                        for span in line.get("spans", []):
                            font_name = str(span.get("font", ""))
                            if is_diagram_font(font_name):
                                continue
                            stext = span.get("text", "")
                            if not stext:
                                continue
                            corrupt, raw_len = count_corrupt_characters(stext)
                            total_corrupt += corrupt
                            total_raw += raw_len
                            block_texts.append(stext)
                            stripped_len = len(stext.strip())
                            if stripped_len > 0:
                                rounded_size = round(float(span.get("size", 10.0)) * 2.0) / 2.0
                                font_size_weights[rounded_size] += stripped_len
                    joined_block = " ".join(block_texts).strip()
                    if joined_block and total_pages >= 3:
                        if by1 <= 0.10 * page_h or by0 <= 0.08 * page_h:
                            page_seen_chrome.add(("top", normalize_template(joined_block)))
                        elif by0 >= 0.90 * page_h or by1 >= 0.92 * page_h:
                            page_seen_chrome.add(("bottom", normalize_template(joined_block)))
                        if (
                            4 <= len(joined_block) <= 45
                            and joined_block.isupper()
                            and any(ch.isalpha() for ch in joined_block)
                        ):
                            page_seen_bylines.add(joined_block)

                for key in page_seen_chrome:
                    if key[1]:
                        chrome_counts[key] += 1
                for bl in page_seen_bylines:
                    byline_counts[bl] += 1
                if wide_lefts:
                    if page_idx % 2 == 0:
                        even_margins.append(min(wide_lefts))
                    else:
                        odd_margins.append(min(wide_lefts))

                if extract_images:
                    for img_info in page.get_images(full=True):
                        xref_page_map[img_info[0]].add(page_idx)
            except Exception:
                continue

        body_size = 10.0
        if font_size_weights:
            weighted_total = sum(font_size_weights.values())
            running = 0
            for sz, weight in sorted(font_size_weights.items()):
                running += weight
                if running >= weighted_total / 2:
                    body_size = sz
                    break

        chrome_threshold = (
            max(2, math.ceil(0.40 * total_pages)) if total_pages >= 3 else total_pages + 1
        )
        repeated_bylines = {
            bl for bl, cnt in byline_counts.items() if total_pages >= 10 and cnt >= 4
        }
        repeated_xrefs = {
            xref for xref, pset in xref_page_map.items() if len(pset) >= DOCUMENT_LOGO_PAGES
        }

        all_blocks: List[Tuple[str, str]] = []
        active_code_entries: List[Optional[Tuple[float, str]]] = []
        all_margins = even_margins + odd_margins
        default_margin_x = statistics.median(all_margins) if all_margins else 0.0
        even_margin_x = statistics.median(even_margins) if even_margins else default_margin_x
        odd_margin_x = statistics.median(odd_margins) if odd_margins else default_margin_x
        pending_footnotes: List[str] = []
        saved_images: List[Path] = []
        image_count = 0
        doc_dhashes: List[int] = []
        doc_image_hashes: Set[str] = set()
        seen_xrefs: Set[int] = set()
        last_code_y1 = 0.0
        last_code_page = -1
        last_prose_bbox: Optional[Tuple[float, float, float, float]] = None
        last_prose_page = -1
        last_prose_bold = False

        def flush_pending_footnotes() -> None:
            while pending_footnotes:
                fn_text = pending_footnotes.pop(0)
                if fn_text:
                    all_blocks.append(("prose", fn_text))

        # Pass 2: Structured page reconstruction
        for page_idx in range(total_pages):
            try:
                page = doc[page_idx]
                page_w = max(float(page.rect.width), 1.0)
                page_h = max(float(page.rect.height), 1.0)
                page_margin_x = even_margin_x if (page_idx % 2 == 0) else odd_margin_x
                pdict = populate_rawdict_text(page.get_text("rawdict", flags=dict_flags))
                text_blocks = [b for b in pdict.get("blocks", []) if b.get("type") == 0]
                try:
                    drawings = page.get_drawings()
                except Exception:
                    drawings = []

                # Pre-scan page for TOC/Index boilerplate pages
                toc_leader_lines = 0
                has_contents_margin = False
                has_index_margin = False
                has_contents_heading = False
                has_index_heading = False
                for block in text_blocks:
                    _, by0, _, by1 = block["bbox"]
                    in_margin = (
                        by1 <= 0.10 * page_h
                        or by0 <= 0.08 * page_h
                        or by0 >= 0.90 * page_h
                        or by1 >= 0.92 * page_h
                    )
                    blk_parts: List[str] = []
                    for line in block.get("lines", []):
                        ltxt = "".join(
                            s.get("text", "")
                            for s in line.get("spans", [])
                            if not is_diagram_font(str(s.get("font", "")))
                        )
                        if ltxt.strip():
                            if TOC_LEADER_PATTERN.search(ltxt):
                                toc_leader_lines += 1
                            blk_parts.append(ltxt)
                    joined_pre = " ".join(blk_parts).strip()
                    if joined_pre:
                        if in_margin:
                            if is_contents_header(joined_pre):
                                has_contents_margin = True
                            if is_index_header(joined_pre):
                                has_index_margin = True
                        elif by0 <= 0.30 * page_h and is_contents_header(joined_pre):
                            has_contents_heading = True
                        elif by0 <= 0.35 * page_h and is_index_header(joined_pre):
                            has_index_heading = True

                if total_pages >= 10:
                    if has_contents_margin:
                        continue
                    if page_idx >= int(0.75 * total_pages) and (
                        has_index_margin or has_index_heading
                    ):
                        break
                    if toc_leader_lines >= 8 or (
                        toc_leader_lines >= 4
                        and (
                            has_contents_heading
                            or page_idx < int(0.25 * total_pages)
                            or page_idx >= int(0.75 * total_pages)
                        )
                    ):
                        continue

                page_items: List[PageItem] = []
                page_footnotes: List[str] = []
                table_bboxes: List[Tuple[float, float, float, float]] = []
                pseudo_bboxes: List[Tuple[float, float, float, float]] = []
                image_bboxes: List[Tuple[float, float, float, float]] = []
                code_bboxes: List[Tuple[float, float, float, float]] = []
                text_caption_pool: List[Tuple[Tuple[float, float, float, float], str]] = []
                prose_bboxes: List[Tuple[float, float, float, float]] = []

                footnote_y = find_footnote_boundary(drawings, text_blocks, page_w, page_h, body_size)

                # Detect chapter-opening epigraph zone above a large display title
                epigraph_cutoff: Optional[float] = None
                if not keep_boilerplate:
                    chapter_ys = []
                    for blk in text_blocks:
                        bb = blk["bbox"]
                        if bb[1] < 0.30 * page_h:
                            continue
                        span_sizes = [
                            float(s.get("size", 0.0))
                            for ln in blk.get("lines", [])
                            for s in ln.get("spans", [])
                            if s.get("text", "").strip() and not is_diagram_font(str(s.get("font", "")))
                        ]
                        if span_sizes and max(span_sizes) >= body_size * 1.80:
                            chapter_ys.append(float(bb[1]))
                    if chapter_ys:
                        top_ch_y = min(chapter_ys)
                        above_blks = [
                            b for b in text_blocks
                            if b["bbox"][3] <= top_ch_y + 2.0 and b["bbox"][1] >= 0.06 * page_h
                        ]
                        if above_blks:
                            all_small = True
                            has_quote_cue = False
                            for blk in above_blks:
                                sp_list = [
                                    s
                                    for ln in blk.get("lines", [])
                                    for s in ln.get("spans", [])
                                    if s.get("text", "").strip()
                                    and not is_diagram_font(str(s.get("font", "")))
                                ]
                                if not sp_list:
                                    continue
                                med_sz = statistics.median(float(s.get("size", body_size)) for s in sp_list)
                                if med_sz > body_size * 0.88:
                                    all_small = False
                                    break
                                joined_ep = normalize_unicode(
                                    " ".join(s.get("text", "").strip() for s in sp_list)
                                ).strip()
                                if joined_ep.startswith(("-", "\u2014")) or any(
                                    "italic" in str(s.get("font", "")).lower() for s in sp_list
                                ):
                                    has_quote_cue = True
                            if all_small and has_quote_cue:
                                epigraph_cutoff = top_ch_y - 2.0

                # 1. Extract Markdown tables using clipped dict spans (no scrambled table.extract)
                try:
                    found_tables = page.find_tables(use_layout=False)
                    for table in getattr(found_tables, "tables", []):
                        tb = tuple(float(v) for v in table.bbox)
                        extracted_rows = extract_table_rows_clean(page, table, dict_flags, body_size)
                        if not is_valid_table(extracted_rows, tb, page_h):
                            continue
                        md_table = format_markdown_table(extracted_rows)
                        if md_table:
                            table_bboxes.append(tb)
                            page_items.append(PageItem(bbox=tb, kind="table", content=md_table))
                except Exception:
                    pass

                for gbbox, gtable in extract_grid_tables(
                    page, drawings, table_bboxes, dict_flags, body_size, page_h
                ):
                    table_bboxes.append(gbbox)
                    page_items.append(PageItem(bbox=gbbox, kind="table", content=gtable))

                # 1b. Detect framed pseudocode boxes before diagram clustering
                framed_boxes = find_framed_boxes(drawings, page_w, page_h)
                for fbox in framed_boxes:
                    if any(rectangle_overlap_ratio(fbox, tb) >= 0.45 for tb in table_bboxes):
                        continue
                    pseudo_item = build_pseudocode_item(fbox, text_blocks, body_size)
                    if pseudo_item is not None:
                        pseudo_bboxes.append(fbox)
                        code_bboxes.append(fbox)
                        page_items.append(pseudo_item)

                # 1c. Detect vector diagram regions BEFORE text extraction to suppress diagram label leakage
                # Protect ALL substantial text, SQL, list and Key Terms/Exercises blocks so callout/code boxes
                # are never misclassified as vector diagrams.
                protected_text_bboxes: List[Tuple[float, float, float, float]] = []
                for blk in text_blocks:
                    bb = tuple(float(v) for v in blk["bbox"])
                    if any(rectangle_overlap_ratio(bb, ex) >= 0.45 for ex in table_bboxes + pseudo_bboxes):
                        continue
                    b_lines = [
                        " ".join(
                            s.get("text", "").strip()
                            for s in ln.get("spans", [])
                            if s.get("text", "").strip() and not is_diagram_font(str(s.get("font", "")))
                        )
                        for ln in blk.get("lines", [])
                    ]
                    btxt = " ".join(l for l in b_lines if l)
                    if not btxt:
                        continue
                    protect_alpha_words = sum(
                        1 for w in btxt.split() if len(w) >= 3 and any(c.isalpha() for c in w)
                    )
                    looks_structured = (
                        any(is_sql_line(l, in_sql_context=True) for l in b_lines if l)
                        or bool(LIST_ITEM_PATTERN.match(btxt))
                        or bool(GLOSSARY_DEFINITION_PATTERN.match(btxt))
                        or btxt.startswith(("Key Terms", "Exercises"))
                    )
                    if (len(btxt) >= 50 and protect_alpha_words >= 6) or looks_structured:
                        protected_text_bboxes.append(bb)

                diagram_bboxes = cluster_vector_drawings(
                    page, table_bboxes + pseudo_bboxes, protected_text_bboxes
                )

                # 2. Extract and classify text blocks
                page_text_chars = 0
                in_sql_stream = False
                in_pseudo_stream = False
                for block in text_blocks:
                    bbox = tuple(float(v) for v in block["bbox"])
                    if any(rectangle_overlap_ratio(bbox, tb) >= 0.50 for tb in table_bboxes):
                        in_sql_stream = False
                        in_pseudo_stream = False
                        continue
                    if any(rectangle_overlap_ratio(bbox, pb) >= 0.55 for pb in pseudo_bboxes):
                        in_sql_stream = False
                        in_pseudo_stream = False
                        continue

                    in_top = bbox[3] <= 0.10 * page_h or bbox[1] <= 0.08 * page_h
                    in_bottom = bbox[1] >= 0.90 * page_h or bbox[3] >= 0.92 * page_h
                    in_outer_band = bbox[3] <= 0.09 * page_h or bbox[1] >= 0.91 * page_h

                    if epigraph_cutoff is not None and bbox[3] <= epigraph_cutoff + 2.0 and not in_top:
                        continue

                    raw_spans = [
                        span
                        for line in block.get("lines", [])
                        for span in line.get("spans", [])
                        if not is_diagram_font(str(span.get("font", "")))
                    ]
                    raw_block_text = " ".join(
                        s.get("text", "") for s in raw_spans if s.get("text", "").strip()
                    ).strip()
                    if not raw_block_text:
                        continue

                    if GARBLED_SYMBOL_PATTERN.search(raw_block_text):
                        continue

                    first_char_size = next(
                        (
                            float(s.get("size", body_size))
                            for s in raw_spans
                            if s.get("text", "").strip()
                        ),
                        body_size,
                    )

                    if PRESSBOOKS_PIPE_CHROME_PATTERN.match(normalize_unicode(raw_block_text)):
                        continue

                    # Strip margin running chrome ONLY when body-sized (preserves large Chapter titles)
                    if (in_top or in_bottom) and first_char_size <= body_size * 1.12:
                        tmpl = normalize_template(raw_block_text)
                        repeat_limit = chrome_threshold
                        if in_outer_band and total_pages >= 8 and len(raw_block_text) <= 100:
                            repeat_limit = min(repeat_limit, 3)
                        if in_top and chrome_counts.get(("top", tmpl), 0) >= repeat_limit:
                            continue
                        if in_bottom and chrome_counts.get(("bottom", tmpl), 0) >= repeat_limit:
                            continue
                        if is_running_header(raw_block_text):
                            continue

                    if raw_block_text in repeated_bylines:
                        continue

                    blk_corrupt, blk_raw = count_corrupt_characters(raw_block_text)
                    if blk_raw > 0 and (blk_corrupt / blk_raw) > 0.15:
                        continue

                    line_records: List[
                        Tuple[Tuple[float, float, float, float], str, float, bool, bool, bool]
                    ] = []
                    for line in block.get("lines", []):
                        lbbox = tuple(float(v) for v in line["bbox"])
                        norm_line, avg_size, is_mono, is_bold, starts_bold_term = join_line_spans(
                            line.get("spans", []), body_size
                        )
                        if not norm_line.strip():
                            continue
                        if PRESSBOOKS_PIPE_CHROME_PATTERN.match(norm_line):
                            continue
                        line_records.append(
                            (lbbox, norm_line, avg_size, is_mono, is_bold, starts_bold_term)
                        )

                    if not line_records:
                        continue
                    line_records = merge_row_records(line_records)

                    clean_joined = "\n".join(rec[1].strip() for rec in line_records)
                    page_text_chars += len(clean_joined)

                    dominant_size = statistics.median(rec[2] for rec in line_records)
                    all_bold = all(rec[4] for rec in line_records)
                    mono_line_ratio = sum(1 for rec in line_records if rec[3]) / len(line_records)

                    # Suppress non-caption, non-prose text labels sitting inside vector diagrams
                    in_diagram = any(
                        rectangle_overlap_ratio(bbox, db) >= 0.45 for db in diagram_bboxes
                    )
                    first_line_stripped = line_records[0][1].strip()
                    has_sql_or_list = (
                        mono_line_ratio >= 0.50
                        or any(is_sql_line(rec[1].strip(), in_sql_context=True) for rec in line_records)
                        or bool(LIST_ITEM_PATTERN.match(first_line_stripped))
                        or bool(GLOSSARY_DEFINITION_PATTERN.match(first_line_stripped))
                        or first_line_stripped.startswith(("Key Terms", "Exercises"))
                    )
                    diagram_alpha_words = sum(
                        1 for w in clean_joined.split() if len(w) >= 3 and any(c.isalpha() for c in w)
                    )
                    # Drop ONLY short floating diagram labels
                    if (
                        in_diagram
                        and not has_sql_or_list
                        and dominant_size < body_size * 1.15
                        and not CAPTION_PATTERN.match(first_line_stripped)
                        and len(clean_joined) < 80
                        and diagram_alpha_words < 8
                    ):
                        continue

                    # Separate bottom-of-page footnotes so they never splice mid-sentence across pages
                    first_tok = line_records[0][1].strip().split()[0] if line_records[0][1].strip() else ""
                    is_footnote = (
                        (footnote_y is not None and bbox[1] >= footnote_y and dominant_size <= body_size * 0.90)
                        or (
                            bbox[1] >= 0.65 * page_h
                            and dominant_size <= body_size * 0.88
                            and first_char_size <= body_size * 0.72
                            and first_tok.isdigit()
                        )
                    )
                    if is_footnote:
                        fn_para = ""
                        for rec in line_records:
                            cleaned_fn = clean_prose_line(rec[1])
                            if cleaned_fn:
                                fn_para = dehyphenate_join(fn_para, cleaned_fn) if fn_para else cleaned_fn
                        if fn_para and not is_diagram_noise(fn_para):
                            fn_para = re.sub(r"^(\d{1,3})\s+", r"[Footnote \1] ", fn_para)
                            page_footnotes.append(fn_para)
                        continue

                    # 2a. Monospace blocks are always code (unless diagram label dump)
                    if mono_line_ratio >= 0.75:
                        positioned_entries: List[Optional[Tuple[float, str]]] = [
                            (float(rec[0][0]) - page_margin_x, rec[1].strip())
                            for rec in line_records
                            if rec[1].strip()
                        ]
                        code_lines = [entry[1] for entry in positioned_entries if entry is not None]
                        joined_code = " ".join(code_lines)
                        if code_lines and not is_diagram_noise(joined_code):
                            code_bboxes.append(bbox)
                            page_items.append(
                                PageItem(
                                    bbox=bbox,
                                    kind="code",
                                    content=format_positioned_code(positioned_entries, body_size),
                                    raw_lines=code_lines,
                                    positioned_lines=positioned_entries,
                                )
                            )
                            in_sql_stream = any(
                                is_sql_line(cl, in_sql_context=True) for cl in code_lines
                            )
                            in_pseudo_stream = False
                        continue

                    # 2b. Check headings BEFORE syntax-based code detection so SQL topic headings
                    #     ("Create Database", "Update Anomaly", "Union", "SELECT Statement",
                    #     "ALTER TABLE", "DROP TABLE") are never hijacked as code blocks.
                    heading_text = " ".join(clean_prose_line(rec[1]) for rec in line_records).strip()
                    starts_valid_heading = bool(heading_text) and (
                        heading_text[0].isupper() or heading_text[0].isdigit()
                    )
                    looks_like_c_code_heading = any(
                        tok in heading_text for tok in (";", "{", "}", "::", "==", "!=", "()")
                    ) or heading_text.startswith(("#include", "#define", "void ", "int ", "return "))
                    max_heading_lines = 4 if dominant_size >= body_size * 1.65 else 2
                    is_heading = (
                        starts_valid_heading
                        and len(line_records) <= max_heading_lines
                        and len(heading_text) <= 140
                        and not CAPTION_PATTERN.match(heading_text)
                        and not LIST_ITEM_PATTERN.match(heading_text)
                        and not CONTAINS_URL_PATTERN.search(heading_text)
                        and "(accessed " not in heading_text.lower()
                        and "->" not in heading_text
                        and "\u2192" not in heading_text
                        and "=" not in heading_text
                        and not looks_like_c_code_heading
                        and (
                            (
                                dominant_size >= body_size * 1.15
                                and not (
                                    dominant_size < body_size * 1.35
                                    and heading_text.endswith(".")
                                )
                            )
                            or (
                                all_bold
                                and dominant_size >= body_size * 0.95
                                and len(heading_text) <= 80
                                and not heading_text.endswith((".", ",", ";", ":"))
                            )
                        )
                    )
                    if is_heading:
                        if dominant_size >= body_size * 1.65:
                            level = "#"
                        elif dominant_size >= body_size * 1.15:
                            level = "##"
                        else:
                            level = "###"
                        page_items.append(
                            PageItem(bbox=bbox, kind="heading", content=f"{level} {heading_text}")
                        )
                        in_sql_stream = False
                        in_pseudo_stream = False
                        continue

                    # 2c. Per-line code/SQL/pseudocode classification with rolling context
                    line_is_code: List[bool] = []
                    line_is_pseudo: List[bool] = []
                    real_code_flags: List[bool] = []
                    local_sql_ctx = in_sql_stream
                    local_pseudo_ctx = in_pseudo_stream
                    for rec in line_records:
                        l_trimmed = rec[1].strip()
                        is_pseudo = is_pseudocode_line(l_trimmed, in_pseudo_context=local_pseudo_ctx)
                        is_direct_code = rec[3] or is_code_line(
                            l_trimmed, in_code_context=local_sql_ctx
                        )
                        flagged = is_direct_code or is_pseudo
                        real_code_flags.append(is_direct_code)
                        line_is_code.append(flagged)
                        line_is_pseudo.append(is_pseudo)
                        if is_sql_line(l_trimmed, in_sql_context=local_sql_ctx):
                            local_sql_ctx = True
                        elif not flagged and count_prose_words(l_trimmed) >= 2:
                            local_sql_ctx = False
                        if is_pseudo:
                            local_pseudo_ctx = True
                        elif not flagged and count_prose_words(l_trimmed) >= 3:
                            local_pseudo_ctx = False

                    code_line_count = sum(1 for flag in line_is_code if flag)
                    pseudo_line_count = sum(1 for flag in line_is_pseudo if flag)
                    # Avoid fencing isolated 1-line piecewise math cases ("if x = 0", "if x is even")
                    if (
                        len(line_records) == 1
                        and pseudo_line_count == 1
                        and not real_code_flags[0]
                        and not in_pseudo_stream
                        and not PSEUDOCODE_SIGNATURE.match(line_records[0][1].strip())
                        and "\u2190" not in line_records[0][1]
                        and "\u2194" not in line_records[0][1]
                    ):
                        line_is_code[0] = False
                        line_is_pseudo[0] = False
                        code_line_count = 0
                        pseudo_line_count = 0
                    is_syntax_code = (
                        code_line_count > 0
                        and dominant_size <= body_size * 1.10
                        and (code_line_count / len(line_records)) >= 0.60
                    )
                    if is_syntax_code:
                        min_lx = min(rec[0][0] for rec in line_records)
                        indent_unit = max(body_size * 0.85, 8.0)
                        code_lines: List[str] = []
                        positioned_entries = []
                        is_pure_pseudo = pseudo_line_count > 0 and not any(real_code_flags)
                        for rec in line_records:
                            txt_c = rec[1].rstrip()
                            if not txt_c.strip():
                                continue
                            if is_pure_pseudo:
                                lvl = max(0, min(8, int(round((rec[0][0] - min_lx) / indent_unit))))
                                code_lines.append(("  " * lvl) + txt_c.strip())
                            else:
                                stripped_code = txt_c.strip()
                                code_lines.append(stripped_code)
                                positioned_entries.append(
                                    (float(rec[0][0]) - page_margin_x, stripped_code)
                                )
                        if code_lines:
                            code_bboxes.append(bbox)
                            rendered_code = (
                                ("```\n" + "\n".join(code_lines) + "\n```")
                                if is_pure_pseudo
                                else format_positioned_code(positioned_entries, body_size)
                            )
                            page_items.append(
                                PageItem(
                                    bbox=bbox,
                                    kind="code",
                                    content=rendered_code,
                                    raw_lines=code_lines,
                                    positioned_lines=positioned_entries,
                                )
                            )
                            in_sql_stream = any(
                                is_sql_line(cl, in_sql_context=True) for cl in code_lines
                            )
                            in_pseudo_stream = is_pure_pseudo
                        continue

                    # 2d. Reconstruct prose paragraphs (splitting any embedded SQL/code lines cleanly)
                    prose_bboxes.append(bbox)
                    paragraphs: List[Tuple[str, str, Tuple[float, float, float, float]]] = []
                    current_para = ""
                    para_bbox: Optional[Tuple[float, float, float, float]] = None
                    paragraph_start_x = 0.0
                    current_code: List[str] = []
                    cur_code_bbox: Optional[Tuple[float, float, float, float]] = None
                    prev_bbox: Optional[Tuple[float, float, float, float]] = None
                    prev_height = max(body_size, 10.0)
                    in_key_terms_block = line_records[0][1].strip().startswith("Key Terms")

                    def flush_current_paragraph() -> None:
                        nonlocal current_para, para_bbox, paragraph_start_x
                        if current_para and para_bbox is not None and not is_diagram_noise(current_para):
                            for piece in split_inline_bullets(current_para):
                                if piece and not is_diagram_noise(piece):
                                    paragraphs.append(("prose", piece, para_bbox))
                        current_para = ""
                        para_bbox = None
                        paragraph_start_x = 0.0

                    def flush_current_code() -> None:
                        nonlocal current_code, cur_code_bbox
                        if current_code and cur_code_bbox is not None:
                            paragraphs.append(
                                ("code", "```\n" + "\n".join(current_code) + "\n```", cur_code_bbox)
                            )
                            code_bboxes.append(cur_code_bbox)
                        current_code = []
                        cur_code_bbox = None

                    for idx_l, (lbbox, norm_line, avg_size, _, _, starts_bold_term) in enumerate(
                        line_records
                    ):
                        strong_pseudo = line_is_pseudo[idx_l] and (
                            bool(current_code)
                            or in_pseudo_stream
                            or bool(PSEUDOCODE_SIGNATURE.match(norm_line.strip()))
                            or ("\u2190" in norm_line)
                            or ("\u2194" in norm_line)
                        )
                        if line_is_code[idx_l] and (
                            is_sql_line(
                                norm_line.strip(),
                                in_sql_context=bool(current_code) or in_sql_stream,
                            )
                            or strong_pseudo
                            or line_records[idx_l][3]
                        ):
                            flush_current_paragraph()
                            current_code.append(norm_line.rstrip())
                            if cur_code_bbox is None:
                                cur_code_bbox = lbbox
                            else:
                                cur_code_bbox = (
                                    min(cur_code_bbox[0], lbbox[0]),
                                    min(cur_code_bbox[1], lbbox[1]),
                                    max(cur_code_bbox[2], lbbox[2]),
                                    max(cur_code_bbox[3], lbbox[3]),
                                )
                            if line_is_pseudo[idx_l]:
                                in_pseudo_stream = True
                            else:
                                in_sql_stream = True
                            prev_bbox = lbbox
                            continue

                        if current_code:
                            flush_current_code()

                        cleaned = clean_prose_line(norm_line)
                        if not cleaned:
                            continue

                        if is_math_display(cleaned) and len(line_records) <= 3:
                            flush_current_paragraph()
                            paragraphs.append(("math", f"$$\n{cleaned}\n$$", lbbox))
                            prev_bbox = lbbox
                            in_sql_stream = False
                            in_pseudo_stream = False
                            continue

                        line_h = max(lbbox[3] - lbbox[1], avg_size, 8.0)
                        starts_list = bool(LIST_ITEM_PATTERN.match(cleaned))
                        starts_glossary = in_key_terms_block and (
                            starts_bold_term or bool(GLOSSARY_DEFINITION_PATTERN.match(cleaned))
                        )

                        if prev_bbox is not None and current_para and para_bbox is not None:
                            v_gap = lbbox[1] - prev_bbox[3]
                            indent_shift = lbbox[0] - prev_bbox[0]
                            current_is_list = bool(LIST_ITEM_PATTERN.match(current_para))
                            list_outdent = (
                                current_is_list
                                and lbbox[0] < paragraph_start_x - 6.0
                                and cleaned[0].isupper()
                            )
                            hanging_reset = (
                                not current_is_list
                                and prev_bbox[0] > paragraph_start_x + 10.0
                                and indent_shift < -10.0
                                and abs(lbbox[0] - paragraph_start_x) <= 4.0
                            )
                            same_row_split = abs(lbbox[1] - prev_bbox[1]) < 0.5 * prev_height and (
                                lbbox[0] - prev_bbox[2] > 18.0
                            )
                            is_para_break = (
                                starts_list
                                or starts_glossary
                                or list_outdent
                                or hanging_reset
                                or same_row_split
                                or v_gap > 1.3 * prev_height
                                or (
                                    indent_shift > 10.0
                                    and current_para.endswith((".", "!", "?", ":", '"', ")"))
                                )
                            )
                            if is_para_break:
                                flush_current_paragraph()
                                current_para = cleaned
                                para_bbox = lbbox
                                paragraph_start_x = lbbox[0]
                            else:
                                current_para = dehyphenate_join(current_para, cleaned)
                                para_bbox = (
                                    min(para_bbox[0], lbbox[0]),
                                    min(para_bbox[1], lbbox[1]),
                                    max(para_bbox[2], lbbox[2]),
                                    max(para_bbox[3], lbbox[3]),
                                )
                        else:
                            current_para = cleaned
                            para_bbox = lbbox
                            paragraph_start_x = lbbox[0]
                        prev_bbox = lbbox
                        prev_height = line_h
                        if count_prose_words(cleaned) >= 2:
                            in_sql_stream = False
                            in_pseudo_stream = False

                    flush_current_paragraph()
                    flush_current_code()

                    for kind, para_text, tight_bbox in paragraphs:
                        if kind == "prose":
                            text_caption_pool.append((tight_bbox, para_text))
                        page_items.append(
                            PageItem(
                                bbox=tight_bbox,
                                kind=kind,
                                content=para_text,
                                is_bold_block=(kind == "prose" and all_bold),
                            )
                        )

                # 3. Extract & filter raster images with interleaved Markdown captions
                has_large_raster = False
                if extract_images:
                    fig_seq = 0
                    for img_info in page.get_images(full=True):
                        xref = img_info[0]
                        smask = img_info[1]
                        if xref in repeated_xrefs or xref in seen_xrefs:
                            continue
                        rects = page.get_image_rects(xref)
                        if rects:
                            rect = rects[0]
                            ibbox = (float(rect.x0), float(rect.y0), float(rect.x1), float(rect.y1))
                            if (
                                (ibbox[2] - ibbox[0]) * (ibbox[3] - ibbox[1])
                            ) >= 0.60 * page_w * page_h:
                                has_large_raster = True
                        else:
                            ibbox = (0.0, page_h * 0.5, page_w, page_h * 0.5)

                        seen_xrefs.add(xref)
                        fig_seq += 1
                        png_dest = (
                            images_dir / f"{stem}_p{page_idx + 1}_fig{fig_seq}"
                        ).with_suffix(".png")
                        save_status = "decode_error"

                        if smask <= 0:
                            try:
                                base_img = doc.extract_image(xref)
                                raw_bytes = base_img.get("image")
                                if raw_bytes:
                                    save_status = save_filtered_png(
                                        raw_bytes,
                                        png_dest,
                                        doc_dhashes,
                                        corpus_state,
                                        doc_image_hashes,
                                        enable_dedup=enable_dedup,
                                    )
                            except Exception:
                                save_status = "decode_error"

                        if save_status == "decode_error":
                            try:
                                pix = pdf_engine.Pixmap(doc, xref)
                                if pix.n - pix.alpha >= 4:
                                    pix = pdf_engine.Pixmap(pdf_engine.csRGB, pix)
                                if smask > 0:
                                    try:
                                        mask_pix = pdf_engine.Pixmap(doc, smask)
                                        if (
                                            pix.alpha == 0
                                            and mask_pix.width == pix.width
                                            and mask_pix.height == pix.height
                                        ):
                                            pix = pdf_engine.Pixmap(pix, mask_pix)
                                        mask_pix = None
                                    except Exception:
                                        pass
                                png_bytes = pix.tobytes("png")
                                pix = None
                                save_status = save_filtered_png(
                                    png_bytes,
                                    png_dest,
                                    doc_dhashes,
                                    corpus_state,
                                    doc_image_hashes,
                                    enable_dedup=enable_dedup,
                                )
                            except Exception:
                                save_status = "rejected"

                        if save_status == "saved":
                            image_count += 1
                            saved_images.append(png_dest)
                            image_bboxes.append(ibbox)
                            caption = find_nearest_caption(ibbox, text_caption_pool)
                            alt_text = (
                                caption or f"Figure {fig_seq} from {stem} (page {page_idx + 1})"
                            )
                            rel_link = os.path.relpath(png_dest, md_dir).replace("\\", "/")
                            page_items.append(
                                PageItem(
                                    bbox=ibbox, kind="image", content=f"![{alt_text}]({rel_link})"
                                )
                            )

                    # 4. Tier 2: Capture vector diagrams/charts via page.get_drawings()
                    if capture_vectors:
                        excluded = table_bboxes + image_bboxes + code_bboxes
                        vec_clusters = cluster_vector_drawings(page, excluded, prose_bboxes)
                        for vec_idx, vbbox in enumerate(vec_clusters, start=1):
                            png_dest = (
                                images_dir / f"{stem}_p{page_idx + 1}_vec{vec_idx}"
                            ).with_suffix(".png")
                            try:
                                clip_rect = pdf_engine.Rect(*vbbox)
                                pix = page.get_pixmap(clip=clip_rect, dpi=VECTOR_DPI)
                                png_bytes = pix.tobytes("png")
                                pix = None
                                if (
                                    save_filtered_png(
                                        png_bytes,
                                        png_dest,
                                        doc_dhashes,
                                        corpus_state,
                                        doc_image_hashes,
                                        enable_dedup=enable_dedup,
                                    )
                                    == "saved"
                                ):
                                    image_count += 1
                                    saved_images.append(png_dest)
                                    caption = find_nearest_caption(vbbox, text_caption_pool)
                                    alt_text = (
                                        caption
                                        or f"Diagram {vec_idx} from {stem} (page {page_idx + 1})"
                                    )
                                    rel_link = os.path.relpath(png_dest, md_dir).replace("\\", "/")
                                    page_items.append(
                                        PageItem(
                                            bbox=vbbox,
                                            kind="image",
                                            content=f"![{alt_text}]({rel_link})",
                                        )
                                    )
                            except Exception:
                                continue
                else:
                    if page_text_chars < 50:
                        for img_info in page.get_images(full=False):
                            rects = page.get_image_rects(img_info[0])
                            if rects:
                                rect = rects[0]
                                if (rect.width * rect.height) >= 0.60 * page_w * page_h:
                                    has_large_raster = True
                                    break

                if page_text_chars < 50 and has_large_raster:
                    scanned_pages += 1

                ordered_items = sort_reading_order(page_items, page_w)
                for idx_item, item in enumerate(ordered_items):
                    if item.kind == "code" and all_blocks and all_blocks[-1][0] == "code":
                        # Keep side-by-side framed pseudocode boxes as distinct fenced blocks
                        same_box_merge = not any(
                            rectangle_overlap_ratio(item.bbox, pb) >= 0.55 for pb in pseudo_bboxes
                        )
                        if same_box_merge:
                            blank_gap = (last_code_page == page_idx) and (
                                (item.bbox[1] - last_code_y1) > body_size * 1.35
                            )
                            if active_code_entries and item.positioned_lines:
                                if blank_gap:
                                    active_code_entries.append(None)
                                active_code_entries.extend(item.positioned_lines)
                                all_blocks[-1] = (
                                    "code",
                                    format_positioned_code(active_code_entries, body_size),
                                )
                            else:
                                active_code_entries = []
                                all_blocks[-1] = (
                                    "code",
                                    merge_code_blocks(all_blocks[-1][1], item.content, blank_gap),
                                )
                            last_code_y1 = item.bbox[3]
                            last_code_page = page_idx
                            continue

                    can_merge_prose = False
                    if (
                        item.kind == "prose"
                        and all_blocks
                        and all_blocks[-1][0] == "prose"
                        and not item.is_bold_block
                        and not last_prose_bold
                        and not FIELD_SPEC_PATTERN.match(item.content)
                    ):
                        same_page_gap = (
                            (item.bbox[1] - last_prose_bbox[3])
                            if (last_prose_page == page_idx and last_prose_bbox is not None)
                            else None
                        )
                        prev_is_list = bool(LIST_ITEM_PATTERN.match(all_blocks[-1][1]))
                        cross_block_outdent = (
                            prev_is_list
                            and last_prose_bbox is not None
                            and item.bbox[0] < last_prose_bbox[0] - 6.0
                            and bool(item.content)
                            and item.content[0].isupper()
                        )
                        is_para_gap = same_page_gap is not None and same_page_gap > body_size * 0.75
                        if not cross_block_outdent and should_merge_prose_blocks(
                            all_blocks[-1][1], item.content
                        ):
                            can_merge_prose = True
                        elif (
                            not cross_block_outdent
                            and not is_para_gap
                            and same_page_gap is not None
                            and -2.0 <= same_page_gap <= body_size * 0.65
                            and last_prose_bbox is not None
                            and (item.bbox[0] - last_prose_bbox[0]) >= -15.0
                            and not LIST_ITEM_PATTERN.match(item.content)
                            and not GLOSSARY_DEFINITION_PATTERN.match(item.content)
                            and not STRICT_FIGURE_CAPTION.match(all_blocks[-1][1])
                            and not item.content.startswith(("Key Terms", "Exercises", "NOTE:"))
                            and not all_blocks[-1][1].rstrip().endswith((".", "!", "?", ":", ";"))
                        ):
                            can_merge_prose = True

                    if can_merge_prose:
                        prev_kind, prev_text = all_blocks[-1]
                        all_blocks[-1] = (prev_kind, dehyphenate_join(prev_text, item.content))
                        last_prose_bbox = item.bbox
                        last_prose_page = page_idx
                        last_prose_bold = False
                        if pending_footnotes:
                            flush_pending_footnotes()
                            active_code_entries = []
                    else:
                        if pending_footnotes:
                            flush_pending_footnotes()
                        all_blocks.append((item.kind, item.content))
                        if item.kind == "code":
                            active_code_entries = list(item.positioned_lines)
                            last_code_y1 = item.bbox[3]
                            last_code_page = page_idx
                            last_prose_bbox = None
                            last_prose_bold = False
                        elif item.kind == "prose":
                            active_code_entries = []
                            last_prose_bbox = item.bbox
                            last_prose_page = page_idx
                            last_prose_bold = item.is_bold_block
                        else:
                            active_code_entries = []
                            last_prose_bbox = None
                            last_prose_bold = False
                if not ordered_items:
                    flush_pending_footnotes()
                if page_footnotes:
                    pending_footnotes.extend(page_footnotes)
            except Exception:
                continue
        flush_pending_footnotes()
    finally:
        doc.close()

    return ExtractedDocument(
        source_type="pdf",
        page_count=total_pages,
        blocks=all_blocks,
        image_count=image_count,
        scanned_pages=scanned_pages,
        corrupt_characters=total_corrupt,
        raw_characters=total_raw,
        saved_images=saved_images,
        image_dhashes=doc_dhashes,
        image_digests=doc_image_hashes,
    )


def extract_pdf_pypdf(
    pdf_path: Path,
    stem: str,
    images_dir: Path,
    md_dir: Path,
    extract_images: bool,
    enable_dedup: bool,
    corpus_state: CorpusState,
) -> ExtractedDocument:
    """Fallback PDF extraction using pypdf with paragraph merging and image filtering."""
    try:
        reader = pypdf.PdfReader(str(pdf_path))
    except Exception as exc:
        print(f"  [!] Failed to read PDF {pdf_path.name}: {exc}", file=sys.stderr)
        return ExtractedDocument("pdf", 0, [], 0)

    blocks: List[Tuple[str, str]] = []
    saved_images: List[Path] = []
    image_count = 0
    doc_dhashes: List[int] = []
    doc_image_hashes: Set[str] = set()
    total_corrupt = 0
    total_raw = 0

    for page_idx, page in enumerate(reader.pages):
        try:
            page_text = page.extract_text() or ""
            corrupt_count, raw_count = count_corrupt_characters(page_text)
            total_corrupt += corrupt_count
            total_raw += raw_count
            blocks.extend(reconstruct_plain_blocks(page_text))

            if extract_images and hasattr(page, "images"):
                for img_idx, img_file in enumerate(page.images, start=1):
                    png_dest = (
                        images_dir / f"{stem}_p{page_idx + 1}_fig{img_idx}"
                    ).with_suffix(".png")
                    if (
                        save_filtered_png(
                            img_file.data,
                            png_dest,
                            doc_dhashes,
                            corpus_state,
                            doc_image_hashes,
                            enable_dedup=enable_dedup,
                        )
                        == "saved"
                    ):
                        image_count += 1
                        saved_images.append(png_dest)
                        rel_link = os.path.relpath(png_dest, md_dir).replace("\\", "/")
                        blocks.append(
                            (
                                "image",
                                f"![Figure {img_idx} from {stem} (page {page_idx + 1})]({rel_link})",
                            )
                        )
        except Exception:
            continue

    return ExtractedDocument(
        source_type="pdf",
        page_count=len(reader.pages),
        blocks=blocks,
        image_count=image_count,
        corrupt_characters=total_corrupt,
        raw_characters=total_raw,
        saved_images=saved_images,
        image_dhashes=doc_dhashes,
        image_digests=doc_image_hashes,
    )


# =========================================================================
# DOCX & Plain Text Extraction
# =========================================================================


def extract_docx_document(
    docx_path: Path,
    stem: str,
    images_dir: Path,
    md_dir: Path,
    extract_images: bool,
    enable_dedup: bool,
    corpus_state: CorpusState,
) -> ExtractedDocument:
    """Structure-aware DOCX extractor preserving headings, lists, tables, and inline images."""
    blocks: List[Tuple[str, str]] = []
    saved_images: List[Path] = []
    image_count = 0
    doc_dhashes: List[int] = []
    doc_image_hashes: Set[str] = set()
    total_corrupt = 0
    total_raw = 0

    w_ns = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"
    a_ns = "http://schemas.openxmlformats.org/drawingml/2006/main"
    r_ns = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    ns = {"w": w_ns, "a": a_ns, "r": r_ns}

    try:
        with zipfile.ZipFile(docx_path, "r") as zf:
            rel_targets: Dict[str, str] = {}
            if "word/_rels/document.xml.rels" in zf.namelist():
                rels_root = ET.fromstring(zf.read("word/_rels/document.xml.rels"))
                for rel in rels_root:
                    rid = rel.attrib.get("Id")
                    target = rel.attrib.get("Target", "")
                    if rid and target:
                        if target.startswith("/"):
                            normalized = target.lstrip("/")
                        else:
                            normalized = posixpath.normpath(f"word/{target}")
                        rel_targets[rid] = normalized

            saved_media: Dict[str, Path] = {}
            if "word/document.xml" in zf.namelist():
                root = ET.fromstring(zf.read("word/document.xml"))
                body = root.find("w:body", ns)
                if body is not None:
                    code_buffer: List[str] = []

                    def flush_code() -> None:
                        if code_buffer:
                            blocks.append(("code", "```\n" + "\n".join(code_buffer) + "\n```"))
                            code_buffer.clear()

                    for child in body:
                        tag = child.tag.split("}")[-1]
                        if tag == "tbl":
                            flush_code()
                            table_rows: List[List[str]] = []
                            for tr in child.findall("w:tr", ns):
                                row_cells: List[str] = []
                                for tc in tr.findall("w:tc", ns):
                                    cell_parts = [
                                        t.text for t in tc.findall(".//w:t", ns) if t.text
                                    ]
                                    row_cells.append("".join(cell_parts))
                                table_rows.append(row_cells)
                            md_table = format_markdown_table(table_rows)
                            if md_table:
                                blocks.append(("table", md_table))
                            continue

                        if tag != "p":
                            continue

                        if extract_images:
                            for blip in child.findall(".//a:blip", ns):
                                rid = blip.attrib.get(f"{{{r_ns}}}embed")
                                media_path = rel_targets.get(rid or "")
                                if media_path and media_path in zf.namelist():
                                    if media_path not in saved_media:
                                        png_dest = (
                                            images_dir / f"{stem}_fig{len(saved_media) + 1}"
                                        ).with_suffix(".png")
                                        if (
                                            save_filtered_png(
                                                zf.read(media_path),
                                                png_dest,
                                                doc_dhashes,
                                                corpus_state,
                                                doc_image_hashes,
                                                enable_dedup=enable_dedup,
                                            )
                                            == "saved"
                                        ):
                                            saved_media[media_path] = png_dest
                                            saved_images.append(png_dest)
                                            image_count += 1
                                    if media_path in saved_media:
                                        flush_code()
                                        rel_link = os.path.relpath(
                                            saved_media[media_path], md_dir
                                        ).replace("\\", "/")
                                        blocks.append(
                                            ("image", f"![Figure from {stem}]({rel_link})")
                                        )

                        raw_parts = [t.text for t in child.findall(".//w:t", ns) if t.text]
                        raw_text = "".join(raw_parts)
                        corrupt_count, raw_count = count_corrupt_characters(raw_text)
                        total_corrupt += corrupt_count
                        total_raw += raw_count
                        if not raw_text.strip():
                            flush_code()
                            continue

                        style_node = child.find("./w:pPr/w:pStyle", ns)
                        style_val = (
                            style_node.attrib.get(f"{{{w_ns}}}val", "")
                            if style_node is not None
                            else ""
                        )
                        is_list = child.find("./w:pPr/w:numPr", ns) is not None

                        named_fonts = [
                            (
                                rf.attrib.get(f"{{{w_ns}}}ascii")
                                or rf.attrib.get(f"{{{w_ns}}}hAnsi")
                                or ""
                            )
                            for rf in child.findall(".//w:rFonts", ns)
                        ]
                        named_fonts = [font for font in named_fonts if font]
                        is_code_para = bool(named_fonts) and all(
                            any(h in font.lower() for h in MONOSPACE_HINTS) for font in named_fonts
                        )
                        if is_code_para or "code" in style_val.lower():
                            code_buffer.append(normalize_unicode(raw_text).rstrip())
                            continue

                        flush_code()
                        cleaned = clean_prose_line(raw_text)
                        if not cleaned:
                            continue

                        heading_match = re.match(r"Heading(\d)", style_val, re.IGNORECASE)
                        if style_val.lower() == "title":
                            blocks.append(("heading", f"# {cleaned}"))
                        elif heading_match:
                            level = min(6, max(1, int(heading_match.group(1))))
                            blocks.append(("heading", f"{'#' * level} {cleaned}"))
                        elif is_list:
                            blocks.append(("prose", f"- {cleaned}"))
                        elif is_math_display(cleaned):
                            blocks.append(("math", f"$$\n{cleaned}\n$$"))
                        else:
                            blocks.append(("prose", cleaned))

                    flush_code()
    except Exception as exc:
        print(f"  [!] Failed to read DOCX {docx_path.name}: {exc}", file=sys.stderr)
        return ExtractedDocument("docx", 0, [], 0)

    return ExtractedDocument(
        source_type="docx",
        page_count=1,
        blocks=blocks,
        image_count=image_count,
        corrupt_characters=total_corrupt,
        raw_characters=total_raw,
        saved_images=saved_images,
        image_dhashes=doc_dhashes,
        image_digests=doc_image_hashes,
    )


def reconstruct_plain_blocks(raw_text: str) -> List[Tuple[str, str]]:
    """Reconstructs structured Markdown blocks from plain TXT/MD input."""
    normalized = normalize_unicode(raw_text)
    blocks: List[Tuple[str, str]] = []
    in_fence = False
    fence_lines: List[str] = []
    para_lines: List[str] = []

    def flush_paragraph() -> None:
        if not para_lines:
            return
        merged = para_lines[0]
        for nxt in para_lines[1:]:
            merged = dehyphenate_join(merged, nxt)
        para_lines.clear()
        if is_math_display(merged):
            blocks.append(("math", f"$$\n{merged}\n$$"))
        else:
            for piece in split_inline_bullets(merged):
                if piece:
                    blocks.append(("prose", piece))

    for raw_line in normalized.splitlines():
        stripped = raw_line.strip()
        if stripped.startswith("```"):
            flush_paragraph()
            if in_fence:
                fence_lines.append(stripped)
                blocks.append(("code", "\n".join(fence_lines)))
                fence_lines = []
                in_fence = False
            else:
                in_fence = True
                fence_lines = [stripped]
            continue

        if in_fence:
            fence_lines.append(raw_line.rstrip())
            continue

        if not stripped:
            flush_paragraph()
            continue

        if stripped.startswith("#"):
            flush_paragraph()
            blocks.append(("heading", stripped))
            continue

        if stripped.startswith("|") and stripped.endswith("|"):
            flush_paragraph()
            if blocks and blocks[-1][0] == "table":
                blocks[-1] = ("table", blocks[-1][1] + "\n" + stripped)
            else:
                blocks.append(("table", stripped))
            continue

        cleaned = clean_prose_line(raw_line)
        if not cleaned:
            continue

        if LIST_ITEM_PATTERN.match(cleaned):
            flush_paragraph()
            blocks.append(("prose", cleaned))
            continue

        para_lines.append(cleaned)

    flush_paragraph()
    if fence_lines:
        fence_lines.append("```")
        blocks.append(("code", "\n".join(fence_lines)))

    return blocks


# =========================================================================
# Boilerplate Filtering, Quality Gate & Deduplication
# =========================================================================


def strip_references(blocks: List[Tuple[str, str]]) -> List[Tuple[str, str]]:
    """Strips trailing References/Bibliography wall in the final 35% of a document."""
    total = len(blocks)
    if total < 6:
        return blocks

    cutoff_start = int(total * 0.65)
    for idx in range(cutoff_start, total):
        kind, text = blocks[idx]
        if kind == "heading" and REFERENCE_HEADING_PATTERN.match(text.strip()):
            trailing = [b[1] for b in blocks[idx + 1 : idx + 15] if b[0] == "prose"]
            if not trailing:
                return blocks[:idx]
            citation_hits = sum(1 for item in trailing if CITATION_LINE_PATTERN.search(item))
            if (citation_hits / len(trailing)) >= 0.40:
                return blocks[:idx]
    return blocks


def normalize_heading_blocks(blocks: List[Tuple[str, str]]) -> List[Tuple[str, str]]:
    """Merges split chapter number+title headings and fixes skipped Markdown heading levels."""
    if not blocks:
        return blocks

    merged: List[Tuple[str, str]] = []
    idx = 0
    total = len(blocks)
    while idx < total:
        kind, text = blocks[idx]
        if (
            kind == "heading"
            and idx + 1 < total
            and blocks[idx + 1][0] == "heading"
        ):
            cur = text.strip()
            nxt = blocks[idx + 1][1].strip()
            num_match = re.match(r"^(#{1,2})\s+(\d{1,2})\s*$", cur)
            title_match = re.match(r"^(#{1,2})\s+([A-Z][^\n]{1,120})$", nxt)
            if num_match and title_match and not re.match(r"^\d", title_match.group(2)):
                merged.append(("heading", f"# Chapter {num_match.group(2)}: {title_match.group(2)}"))
                idx += 2
                continue
            if (
                idx < 4
                and cur.startswith("# ")
                and nxt.startswith("# ")
                and not CHAPTER_HEADING_PATTERN.match(cur)
                and not CHAPTER_HEADING_PATTERN.match(nxt)
                and len(cur) + len(nxt) <= 120
            ):
                merged.append(("heading", f"{cur} {nxt[2:].strip()}"))
                idx += 2
                continue
        merged.append((kind, text))
        idx += 1

    # In multi-chapter books, demote non-chapter/non-appendix # headings after first chapter to ##
    chapter_h1_positions = [
        i
        for i, (k, t) in enumerate(merged)
        if k == "heading" and re.match(r"^#\s+chapter\s+\d+\b", t.strip(), re.IGNORECASE)
    ]
    if len(chapter_h1_positions) >= 2:
        first_ch_pos = chapter_h1_positions[0]
        demoted: List[Tuple[str, str]] = []
        for i, (k, t) in enumerate(merged):
            if (
                i > first_ch_pos
                and k == "heading"
                and t.startswith("# ")
                and not re.match(r"^#\s+(?:chapter\s+\d+|appendix\s+[A-Z0-9]+)\b", t.strip(), re.IGNORECASE)
                and not BACKMATTER_HEADING_PATTERN.match(t.strip())
            ):
                demoted.append((k, "#" + t))
            else:
                demoted.append((k, t))
        merged = demoted
        if merged and merged[0][0] == "heading" and merged[0][1].startswith("## "):
            merged[0] = ("heading", "# " + merged[0][1][3:])

    # Promote ### -> ## if document has # and ### headings but zero ## headings
    has_h1 = any(k == "heading" and t.startswith("# ") for k, t in merged)
    has_h2 = any(k == "heading" and t.startswith("## ") for k, t in merged)
    has_h3 = any(k == "heading" and t.startswith("### ") for k, t in merged)
    if has_h1 and has_h3 and not has_h2:
        merged = [
            (k, "## " + t[4:] if (k == "heading" and t.startswith("### ")) else t)
            for k, t in merged
        ]
    return merged


def merge_stray_sql_starters(blocks: List[Tuple[str, str]]) -> List[Tuple[str, str]]:
    """Prepends standalone DELETE/ADD prose lines into the immediately following code block."""
    out: List[Tuple[str, str]] = []
    idx = 0
    while idx < len(blocks):
        kind, text = blocks[idx]
        if (
            kind == "prose"
            and text.strip() in ("DELETE", "ADD")
            and idx + 1 < len(blocks)
            and blocks[idx + 1][0] == "code"
        ):
            nxt_code = blocks[idx + 1][1]
            body = nxt_code[4:] if nxt_code.startswith("```\n") else nxt_code
            out.append(("code", f"```\n{text.strip()}\n{body}"))
            idx += 2
            continue
        out.append((kind, text))
        idx += 1
    return out


def strip_exercise_blocks(blocks: List[Tuple[str, str]]) -> List[Tuple[str, str]]:
    """Strips unsolved end-of-chapter Exercises/Problems sections up to the next # heading."""
    kept: List[Tuple[str, str]] = []
    in_exercises = False
    for kind, text in blocks:
        stripped = text.strip()
        if kind == "heading" and EXERCISE_HEADING_PATTERN.match(stripped):
            in_exercises = True
            continue
        if in_exercises:
            if kind == "heading" and stripped.startswith("# "):
                in_exercises = False
            else:
                continue
        kept.append((kind, text))
    return kept


def strip_boilerplate_blocks(
    blocks: List[Tuple[str, str]],
    extract_images: bool,
) -> List[Tuple[str, str]]:
    """
    Removes low-signal textbook boilerplate (frontmatter copyright/CC-license/Preface/
    About the Book/Acknowledgements blocks before Chapter 0/1, per-chapter Attribution
    footers, trailing Index/Image Credits/About the Authors/Versioning History/Colophon,
    and orphan Figure/Table captions in --no-images mode).
    """
    total = len(blocks)
    if total == 0:
        return blocks

    # Detect multi-chapter books (e.g., >= 2 Chapter headings, with Chapter 0/1 in first 20%)
    chapter_indices = [
        idx
        for idx, (k, t) in enumerate(blocks)
        if k == "heading" and CHAPTER_HEADING_PATTERN.match(t.strip())
    ]
    start_idx = 0
    if len(chapter_indices) >= 2 and chapter_indices[0] <= max(40, int(total * 0.20)):
        # Keep the single book title heading (if present) + jump straight to Chapter 0/1
        title_block = next(
            ((k, t) for k, t in blocks[: min(5, chapter_indices[0])] if k == "heading"),
            None,
        )
        start_idx = chapter_indices[0]
        prefix_blocks = [title_block] if title_block else []
    else:
        prefix_blocks = []

    front_cutoff = max(15, int(total * 0.12))
    back_cutoff = int(total * 0.72)
    cleaned: List[Tuple[str, str]] = list(prefix_blocks)
    skip_attribution_remaining = 0
    in_frontmatter_section = False
    in_backmatter = False
    in_key_terms = False

    for idx in range(start_idx, total):
        kind, text = blocks[idx]
        stripped = text.strip()
        if not stripped:
            continue

        # 1. Strip trailing Index / Image Credits / About the Authors / Versioning History / Colophon
        if idx >= back_cutoff and kind == "heading" and BACKMATTER_HEADING_PATTERN.match(stripped):
            in_backmatter = True
            continue
        if in_backmatter:
            continue

        # 2. Strip Preface / About the Book / Acknowledgements in the first 15% of non-chapter docs
        if idx < int(total * 0.15) and kind == "heading" and FRONTMATTER_SECTION_HEADING_PATTERN.match(stripped):
            in_frontmatter_section = True
            continue
        if in_frontmatter_section:
            if kind == "heading" and stripped.startswith("# ") and not FRONTMATTER_SECTION_HEADING_PATTERN.match(stripped):
                in_frontmatter_section = False
            else:
                continue

        # 3. Strip chapter Attribution / Image Attributions short sections
        if kind == "heading" and ATTRIBUTION_HEADING_PATTERN.match(stripped):
            skip_attribution_remaining = 8
            continue
        if skip_attribution_remaining > 0:
            if kind == "heading":
                skip_attribution_remaining = 0
            else:
                skip_attribution_remaining -= 1
                continue

        # 4. Strip frontmatter CC-license / APA citation / Pressbooks colophon & course download boilerplate
        if idx < front_cutoff and kind == "prose" and FRONTMATTER_BOILERPLATE_PATTERN.search(stripped):
            continue
        if kind == "prose" and COURSE_BOILERPLATE_PATTERN.search(stripped):
            continue

        # 5. In text-only (--no-images) mode, drop standalone orphan Figure captions and image-only prompts
        if not extract_images and kind == "prose" and len(stripped) <= 400:
            if STRICT_FIGURE_CAPTION.match(stripped) or "(see image credits" in stripped.lower():
                continue
            if len(stripped) <= 180 and ORPHAN_FIGURE_CAPTION_PATTERN.match(stripped):
                sentence_ends = len(re.findall(r"[.!?](?:\s|$)", stripped))
                if sentence_ends <= 2 and " by " in stripped.lower():
                    continue
            if ORPHAN_TABLE_ATTRIB_CAPTION_PATTERN.match(stripped) and len(stripped) <= 115:
                continue
            if BARE_FIGURE_CAPTION_PATTERN.match(stripped):
                continue

        # 6. Format Key Terms glossary definitions cleanly as "- **term:** definition"
        if KEY_TERMS_HEADER_PATTERN.match(stripped):
            in_key_terms = True
            cleaned.append(("heading", "### Key Terms"))
            continue
        if in_key_terms:
            if kind == "heading" or stripped.startswith(("Exercises", "1.", "1)")):
                in_key_terms = False
            elif kind == "prose":
                # Move a stolen trailing lowercase word back onto the previous bullet
                if (
                    cleaned
                    and cleaned[-1][0] == "prose"
                    and cleaned[-1][1].startswith("- **")
                    and re.search(r"\b(?:is|a|an|the|on|of|in|to|for|relational|system)\s*$", cleaned[-1][1])
                ):
                    stolen = re.match(r"^([a-z]+)\s+([A-Za-z][A-Za-z0-9\s()\-/']{1,60}):\s+(.+)$", stripped)
                    if stolen:
                        cleaned[-1] = ("prose", f"{cleaned[-1][1]} {stolen.group(1)}")
                        cleaned.append(("prose", f"- **{stolen.group(2).strip()}:** {stolen.group(3).strip()}"))
                        continue

                # Split two glossary entries fused onto one line
                term_match = re.match(r"^([A-Za-z][A-Za-z0-9\s()\-/']{1,65}):\s+(.+)$", stripped)
                if term_match:
                    head = term_match.group(1).strip()
                    defn = term_match.group(2).strip()
                    fused = re.search(r"\s+(candidate key|ASC|DESC|DBA|SQL|DDL|DML):\s+(.+)$", defn)
                    if fused:
                        cleaned.append(("prose", f"- **{head}:** {defn[: fused.start()].strip()}"))
                        cleaned.append(("prose", f"- **{fused.group(1)}:** {fused.group(2).strip()}"))
                    else:
                        cleaned.append(("prose", f"- **{head}:** {defn}"))
                    continue

        cleaned.append((kind, text))

    return cleaned


def deduplicate_paragraphs(
    blocks: List[Tuple[str, str]], corpus_state: CorpusState, enable_dedup: bool
) -> Tuple[List[Tuple[str, str]], Set[str]]:
    """Removes repeated boilerplate prose paragraphs without mutating corpus_state."""
    if not enable_dedup:
        return blocks, set()

    seen_in_doc: Set[str] = set()
    kept: List[Tuple[str, str]] = []
    doc_hashes: Set[str] = set()

    for kind, text in blocks:
        if kind != "prose" or len(text) < 40:
            kept.append((kind, text))
            continue
        norm = " ".join(text.lower().split())
        digest = hashlib.sha256(norm.encode("utf-8")).hexdigest()
        if digest in seen_in_doc:
            continue
        if corpus_state.paragraph_counts[digest] >= 3:
            continue
        seen_in_doc.add(digest)
        doc_hashes.add(digest)
        kept.append((kind, text))

    return kept, doc_hashes


def evaluate_quality(
    doc: ExtractedDocument, blocks: Sequence[Tuple[str, str]]
) -> Tuple[float, str]:
    """Computes FineWeb/Gopher-style quality score in [0.0, 1.0] and rejection reason."""
    prose_texts = [text for kind, text in blocks if kind in ("prose", "heading")]
    all_texts = [text for kind, text in blocks if kind != "image"]
    if not all_texts:
        return 0.0, "empty"

    score = 1.0
    reasons: List[str] = []

    if doc.raw_characters > 0:
        corrupt_ratio = doc.corrupt_characters / float(doc.raw_characters)
        if corrupt_ratio > 0.01:
            score -= min(0.65, corrupt_ratio * 15.0)
            reasons.append(f"corrupt_encoding={corrupt_ratio:.2%}")

    prose_joined = "\n".join(prose_texts)
    words = prose_joined.split()
    if words:
        avg_word_len = sum(len(w) for w in words) / float(len(words))
        if avg_word_len < 2.8 or avg_word_len > 14.0:
            score -= 0.35
            reasons.append(f"avg_word_len={avg_word_len:.1f}")

        alpha_ratio = sum(1 for w in words if any(ch.isalpha() for ch in w)) / float(len(words))
        if alpha_ratio < 0.60:
            score -= 0.40
            reasons.append(f"alpha_ratio={alpha_ratio:.2f}")

    lines = [
        " ".join(ln.lower().split())
        for text in all_texts
        for ln in text.splitlines()
        if len(ln.strip()) >= 15
    ]
    if len(lines) >= 10:
        unique_lines = len(set(lines))
        dup_line_ratio = 1.0 - (unique_lines / float(len(lines)))
        if dup_line_ratio > 0.30:
            score -= 0.45
            reasons.append(f"dup_lines={dup_line_ratio:.2%}")

    compact = re.sub(r"\s+", " ", prose_joined.lower()).strip()
    if len(compact) >= 500:
        sample = compact[:20000]
        ngrams = Counter(sample[i : i + 10] for i in range(0, len(sample) - 9, 2))
        total_ngrams = sum(ngrams.values())
        if total_ngrams > 0:
            top_share = sum(cnt for _, cnt in ngrams.most_common(10)) / float(total_ngrams)
            if top_share > 0.30:
                score -= 0.35
                reasons.append(f"ngram_loop={top_share:.2%}")

    clamped = max(0.0, min(1.0, round(score, 3)))
    return clamped, ", ".join(reasons)


def build_minhash(text: str) -> Optional[Tuple[int, ...]]:
    """Computes a 64-permutation MinHash signature over word 5-shingles."""
    words = re.findall(r"[a-z0-9]+", text.lower())
    if len(words) < 10:
        return None
    shingle_hashes: Set[int] = set()
    limit = min(len(words) - 4, 8000)
    for idx in range(limit):
        shingle = " ".join(words[idx : idx + 5]).encode("utf-8")
        hval = (
            int.from_bytes(hashlib.blake2b(shingle, digest_size=8).digest(), "little")
            % MINHASH_PRIME
        )
        shingle_hashes.add(hval)

    if not shingle_hashes:
        return None

    signature: List[int] = []
    for coeff_a, coeff_b in MINHASH_COEFFICIENTS:
        min_val = min((coeff_a * h + coeff_b) % MINHASH_PRIME for h in shingle_hashes)
        signature.append(min_val)
    return tuple(signature)


def check_duplicate_document(
    text: str, corpus_state: CorpusState
) -> Tuple[bool, str, str, Optional[Tuple[int, ...]]]:
    """Checks exact SHA-256 and MinHash LSH near-duplicate similarity without mutating state."""
    norm = " ".join(text.lower().split())
    exact_hash = hashlib.sha256(norm.encode("utf-8")).hexdigest()
    if exact_hash in corpus_state.exact_hashes:
        return True, "exact_duplicate", exact_hash, None

    signature = build_minhash(norm)
    if signature is not None:
        candidates: Set[int] = set()
        for band in range(MINHASH_BANDS):
            start = band * MINHASH_ROWS
            key = (band, signature[start : start + MINHASH_ROWS])
            candidates.update(corpus_state.lsh_buckets.get(key, []))

        for candidate_index in candidates:
            other = corpus_state.minhash_signatures[candidate_index]
            matches = sum(1 for a, b in zip(signature, other) if a == b)
            if (matches / float(MINHASH_SIZE)) >= NEAR_DUPLICATE_THRESHOLD:
                return (
                    True,
                    f"near_duplicate(jaccard={matches / MINHASH_SIZE:.2f})",
                    exact_hash,
                    None,
                )

    return False, "", exact_hash, signature


def commit_corpus_state(
    corpus_state: CorpusState,
    exact_hash: Optional[str],
    signature: Optional[Tuple[int, ...]],
    paragraph_hashes: Set[str],
    image_dhashes: Sequence[int],
    image_digests: Set[str],
) -> None:
    """Atomically commits accepted document signatures and image hashes to corpus_state."""
    if exact_hash:
        corpus_state.exact_hashes.add(exact_hash)
    if signature is not None:
        sig_idx = len(corpus_state.minhash_signatures)
        corpus_state.minhash_signatures.append(signature)
        for band in range(MINHASH_BANDS):
            start = band * MINHASH_ROWS
            key = (band, signature[start : start + MINHASH_ROWS])
            corpus_state.lsh_buckets[key].append(sig_idx)
    for digest in paragraph_hashes:
        corpus_state.paragraph_counts[digest] += 1
    for dhash in image_dhashes:
        corpus_state.corpus_dhashes.add(dhash)
    for image_digest in image_digests:
        corpus_state.image_doc_counts[image_digest] += 1


def cleanup_saved_images(saved_images: Sequence[Path]) -> None:
    """Deletes PNG files written for a rejected or deduplicated document."""
    for image_path in saved_images:
        try:
            image_path.unlink(missing_ok=True)
        except OSError:
            pass


# =========================================================================
# Output Writing & CLI Orchestration
# =========================================================================


def build_frontmatter(
    doc_id: str,
    source_type: str,
    pages: int,
    words: int,
    images: int,
    quality_score: float,
) -> str:
    """Formats standardized YAML frontmatter header for Markdown corpus files."""
    safe_id = doc_id.replace('"', "'")
    return (
        "---\n"
        f'doc_id: "{safe_id}"\n'
        f'source_type: "{source_type}"\n'
        f"pages: {pages}\n"
        f"words: {words}\n"
        f"images: {images}\n"
        f"quality_score: {quality_score:.2f}\n"
        "---\n\n"
    )


def write_markdown_outputs(
    stem: str,
    doc: ExtractedDocument,
    blocks: Sequence[Tuple[str, str]],
    quality_score: float,
    output_base: Path,
    text_dir: Path,
    symbols_dir: Path,
    flat: bool,
    frontmatter: bool,
    symbols_view: bool,
) -> Tuple[int, int]:
    """Writes context-preserving primary .md and optional secondary symbols .md."""
    if not blocks:
        return 0, 0

    body = "\n\n".join(content for _, content in blocks if content.strip()).strip()
    if not body:
        return 0, 0

    word_count = sum(len(content.split()) for kind, content in blocks if kind != "image")
    prefix = (
        build_frontmatter(
            doc_id=stem,
            source_type=doc.source_type,
            pages=doc.page_count,
            words=word_count,
            images=doc.image_count,
            quality_score=quality_score,
        )
        if frontmatter
        else ""
    )

    md_path = ((output_base / stem) if flat else (text_dir / stem)).with_suffix(".md")
    md_path.write_text(prefix + body + "\n", encoding="utf-8", newline="\n")

    symbol_words = 0
    if symbols_view:
        symbol_entries: List[str] = []
        for idx, (kind, content) in enumerate(blocks):
            if kind not in ("math", "code", "table"):
                continue
            context_line = ""
            if idx > 0 and blocks[idx - 1][0] in ("prose", "heading"):
                prev = blocks[idx - 1][1].splitlines()[-1].strip()
                context_line = f"> {prev[:200]}\n\n"
            symbol_entries.append(f"{context_line}{content}")
            symbol_words += len(content.split())

        if symbol_entries:
            symbols_dir.mkdir(parents=True, exist_ok=True)
            sym_path = (symbols_dir / f"{stem}_symbols").with_suffix(".md")
            sym_content = (
                f"# {stem} — Equations, Tables & Code\n\n"
                + "\n\n".join(symbol_entries)
                + "\n"
            )
            sym_path.write_text(sym_content, encoding="utf-8", newline="\n")

    return word_count, symbol_words


def unique_stem(source_path: Path, input_root: Path, used_stems: Set[str]) -> str:
    """Generates a collision-free output stem."""
    stem = source_path.stem
    if stem not in used_stems:
        used_stems.add(stem)
        return stem

    rel = source_path.relative_to(input_root).with_suffix("")
    candidate = "_".join(rel.parts)
    counter = 1
    while candidate in used_stems:
        candidate = f"{stem}_{counter}"
        counter += 1
    used_stems.add(candidate)
    return candidate


def extract_corpus_file(
    source_path: Path,
    stem: str,
    output_base: Path,
    text_dir: Path,
    symbols_dir: Path,
    images_dir: Path,
    extract_images: bool,
    capture_vectors: bool,
    flat: bool,
    frontmatter: bool,
    symbols_view: bool,
    keep_references: bool,
    keep_boilerplate: bool,
    strip_exercises: bool,
    min_quality: float,
    enable_dedup: bool,
    corpus_state: CorpusState,
) -> Tuple[str, int, int, int]:
    """Processes one file and returns (status, words, symbol_words, image_count)."""
    ext = source_path.suffix.lower()
    md_dir = output_base if flat else text_dir

    if ext in IMAGE_EXTENSIONS:
        if not extract_images:
            return "skipped", 0, 0, 0
        print(f"[..] Processing IMG:  {source_path.name}")
        try:
            raw_bytes = source_path.read_bytes()
            png_dest = (images_dir / stem).with_suffix(".png")
            doc_dhashes: List[int] = []
            doc_hashes: Set[str] = set()
            if (
                save_filtered_png(
                    raw_bytes,
                    png_dest,
                    doc_dhashes,
                    corpus_state,
                    doc_hashes,
                    enable_dedup=enable_dedup,
                )
                == "saved"
            ):
                commit_corpus_state(corpus_state, None, None, set(), doc_dhashes, doc_hashes)
                print(f"  [OK] Converted -> {png_dest.name} (.png)")
                return "ok", 0, 0, 1
            print(f"  [SKIP] Low-signal or duplicate image: {source_path.name}")
        except Exception as exc:
            print(f"  [!] Failed to convert image {source_path.name}: {exc}", file=sys.stderr)
        return "skipped", 0, 0, 0

    if ext == ".pdf":
        print(f"[..] Processing PDF:  {source_path.name}")
        if HAVE_PYMUPDF:
            doc = extract_pdf_pymupdf(
                source_path,
                stem,
                images_dir,
                md_dir,
                extract_images,
                capture_vectors,
                enable_dedup,
                corpus_state,
                keep_boilerplate=keep_boilerplate,
            )
        elif HAVE_PYPDF:
            doc = extract_pdf_pypdf(
                source_path,
                stem,
                images_dir,
                md_dir,
                extract_images,
                enable_dedup,
                corpus_state,
            )
        else:
            print(
                f"  [WARN] No PDF engine (pymupdf/pypdf) installed for {source_path.name}",
                file=sys.stderr,
            )
            return "skipped", 0, 0, 0
    elif ext == ".docx":
        print(f"[..] Processing DOCX: {source_path.name}")
        doc = extract_docx_document(
            source_path,
            stem,
            images_dir,
            md_dir,
            extract_images,
            enable_dedup,
            corpus_state,
        )
    elif ext in TEXT_EXTENSIONS:
        print(f"[..] Processing TEXT: {source_path.name}")
        try:
            raw_text = source_path.read_text(encoding="utf-8", errors="replace")
            corrupt, raw_len = count_corrupt_characters(raw_text)
            doc = ExtractedDocument(
                source_type=ext.lstrip("."),
                page_count=1,
                blocks=reconstruct_plain_blocks(raw_text),
                image_count=0,
                corrupt_characters=corrupt,
                raw_characters=raw_len,
            )
        except Exception as exc:
            print(f"  [!] Failed to read {source_path.name}: {exc}", file=sys.stderr)
            return "skipped", 0, 0, 0
    else:
        return "skipped", 0, 0, 0

    blocks = normalize_heading_blocks(doc.blocks)
    blocks = merge_stray_sql_starters(blocks)
    if not keep_references:
        blocks = strip_references(blocks)
    if not keep_boilerplate:
        blocks = strip_boilerplate_blocks(blocks, extract_images=extract_images)
    if strip_exercises:
        blocks = strip_exercise_blocks(blocks)

    if doc.scanned_pages > 0:
        print(f"  [WARN] Detected {doc.scanned_pages} scanned/image-only page(s) needing OCR")

    quality_score, reason = evaluate_quality(doc, blocks)
    if quality_score < min_quality:
        cleanup_saved_images(doc.saved_images)
        print(
            f"  [REJECT] Low quality ({quality_score:.2f} < {min_quality:.2f}): {reason or 'noisy'}"
        )
        return "rejected", 0, 0, 0

    exact_hash: Optional[str] = None
    signature: Optional[Tuple[int, ...]] = None
    if enable_dedup:
        dedup_text = "\n".join(text for kind, text in blocks if kind != "image")
        is_dup, dup_reason, exact_hash, signature = check_duplicate_document(
            dedup_text, corpus_state
        )
        if is_dup:
            cleanup_saved_images(doc.saved_images)
            print(f"  [DEDUP] Skipped {source_path.name}: {dup_reason}")
            return "dedup", 0, 0, 0

    blocks, paragraph_hashes = deduplicate_paragraphs(
        blocks, corpus_state, enable_dedup=enable_dedup
    )
    if not any(kind != "image" and text.strip() for kind, text in blocks):
        cleanup_saved_images(doc.saved_images)
        return "skipped", 0, 0, 0

    words_total, words_symbols = write_markdown_outputs(
        stem=stem,
        doc=doc,
        blocks=blocks,
        quality_score=quality_score,
        output_base=output_base,
        text_dir=text_dir,
        symbols_dir=symbols_dir,
        flat=flat,
        frontmatter=frontmatter,
        symbols_view=symbols_view,
    )

    if words_total == 0 and doc.image_count == 0:
        cleanup_saved_images(doc.saved_images)
        return "skipped", 0, 0, 0

    commit_corpus_state(
        corpus_state=corpus_state,
        exact_hash=exact_hash,
        signature=signature,
        paragraph_hashes=paragraph_hashes,
        image_dhashes=doc.image_dhashes,
        image_digests=doc.image_digests,
    )

    print(
        f"  [OK] Quality {quality_score:.2f} | {words_total:,} words (.md) | "
        f"{doc.image_count} figures (.png)"
        + (f" | {words_symbols:,} symbol words" if symbols_view else "")
    )
    return "ok", words_total, words_symbols, doc.image_count


def resolve_smart_path(raw_path: str) -> Path:
    """Resolves paths with fallback support for core/ workspace layouts."""
    path_obj = Path(raw_path)
    if not path_obj.exists():
        if raw_path.startswith("core/") and Path(raw_path[5:]).exists():
            path_obj = Path(raw_path[5:])
        elif (Path("core") / raw_path).exists():
            path_obj = Path("core") / raw_path
    return path_obj.resolve()


def discover_files(input_path: Path, excluded_dirs: Set[Path], recursive: bool) -> List[Path]:
    """Discovers supported files while skipping output and archive directories."""
    supported = {".pdf", ".docx"} | TEXT_EXTENSIONS | IMAGE_EXTENSIONS
    discovered: List[Path] = []

    if not recursive:
        for item in sorted(input_path.iterdir()):
            if item.is_file() and item.suffix.lower() in supported:
                discovered.append(item)
        return discovered

    for root, dirs, files in os.walk(input_path):
        root_path = Path(root).resolve()
        dirs[:] = sorted(
            d
            for d in dirs
            if not d.startswith(".")
            and d != "archive"
            and (root_path / d).resolve() not in excluded_dirs
        )
        for fname in sorted(files):
            fpath = root_path / fname
            if fpath.suffix.lower() in supported:
                discovered.append(fpath)

    return discovered


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Axiom Unified Layout-Aware Multimodal Corpus Extractor (.md & .png only)"
    )
    parser.add_argument(
        "pos_input_dir", nargs="?", default=None, help="Optional positional input directory"
    )
    parser.add_argument(
        "pos_output_dir", nargs="?", default=None, help="Optional positional output directory"
    )
    parser.add_argument(
        "--input-dir", type=str, default=None, help="Input directory (default: asset_sample)"
    )
    parser.add_argument(
        "--output-dir", type=str, default=None, help="Output directory (default: asset_sample)"
    )
    parser.add_argument(
        "--extract-images",
        dest="extract_images",
        action="store_true",
        default=True,
        help="Extract & convert filtered images as PNG (default: enabled)",
    )
    parser.add_argument(
        "--no-images",
        dest="extract_images",
        action="store_false",
        help="Disable image and vector figure extraction",
    )
    parser.add_argument(
        "--no-vector-figures",
        dest="capture_vectors",
        action="store_false",
        default=True,
        help="Disable page.get_drawings() vector diagram rasterization",
    )
    parser.add_argument(
        "--flat",
        action="store_true",
        default=False,
        help="Write <stem>.md directly in output root instead of <output_dir>/text/",
    )
    parser.add_argument(
        "--symbols-view",
        action="store_true",
        default=False,
        help="Also emit secondary symbols/<stem>_symbols.md view with surrounding context",
    )
    parser.add_argument(
        "--frontmatter",
        action="store_true",
        default=False,
        help="Prepend YAML metadata frontmatter to each generated .md file",
    )
    parser.add_argument(
        "--min-quality",
        type=float,
        default=0.45,
        help="Reject documents scoring below this quality threshold [0.0-1.0] (default: 0.45)",
    )
    parser.add_argument(
        "--keep-references",
        action="store_true",
        default=False,
        help="Keep trailing References/Bibliography sections instead of stripping them",
    )
    parser.add_argument(
        "--keep-boilerplate",
        action="store_true",
        default=False,
        help="Keep frontmatter/backmatter copyright boilerplate, chapter attributions, and orphan figure captions",
    )
    parser.add_argument(
        "--strip-exercises",
        action="store_true",
        default=False,
        help="Strip unsolved end-of-chapter Exercises/Problems sections",
    )
    parser.add_argument(
        "--no-dedup",
        dest="enable_dedup",
        action="store_false",
        default=True,
        help="Disable exact/MinHash document and boilerplate paragraph deduplication",
    )
    parser.add_argument(
        "--no-recursive",
        action="store_true",
        default=False,
        help="Only scan top-level input directory without recursing into subfolders",
    )
    args = parser.parse_args()

    in_arg = args.input_dir or args.pos_input_dir or "asset_sample"
    out_arg = args.output_dir or args.pos_output_dir or "asset_sample"

    input_path = resolve_smart_path(in_arg)
    if not input_path.exists():
        fallback = Path("asset_sample").resolve()
        if fallback.exists():
            input_path = fallback
        else:
            print(f"[!] Error: Input directory '{in_arg}' not found.", file=sys.stderr)
            sys.exit(1)

    output_base = resolve_smart_path(out_arg)
    text_dir = output_base / "text"
    symbols_dir = output_base / "symbols"
    images_dir = output_base / "images"

    output_base.mkdir(parents=True, exist_ok=True)
    if not args.flat:
        text_dir.mkdir(parents=True, exist_ok=True)
    if args.symbols_view:
        symbols_dir.mkdir(parents=True, exist_ok=True)
    if args.extract_images:
        images_dir.mkdir(parents=True, exist_ok=True)

    excluded_dirs: Set[Path] = {text_dir.resolve(), symbols_dir.resolve(), images_dir.resolve()}
    if output_base != input_path:
        excluded_dirs.add(output_base.resolve())

    files = discover_files(input_path, excluded_dirs, recursive=not args.no_recursive)
    if not files:
        print(f"[!] No supported files found in {input_path}")
        sys.exit(0)

    pdf_engine_label = (
        "PyMuPDF (layout dict + clipped tables + vectors)"
        if HAVE_PYMUPDF
        else ("pypdf (fallback)" if HAVE_PYPDF else "None")
    )
    img_engine = (
        "Pillow + PyMuPDF (entropy/dHash/vector)"
        if (HAVE_PIL and HAVE_PYMUPDF)
        else ("Pillow" if HAVE_PIL else ("PyMuPDF" if HAVE_PYMUPDF else "None"))
    )

    print(f"[+] Found {len(files)} file(s) in {input_path}")
    print(f"  -> PDF Engine:          {pdf_engine_label}")
    print(
        f"  -> PNG Vision Engine:   {img_engine} "
        f"(images={args.extract_images}, vectors={args.capture_vectors})"
    )
    print(
        f"  -> Quality Gate:        min_quality={args.min_quality:.2f} | "
        f"dedup={args.enable_dedup} | frontmatter={args.frontmatter} | "
        f"strip_boilerplate={not args.keep_boilerplate}"
    )
    print("  -> Output Format:       Strictly .md and .png (context-preserving)")
    print(f"  -> Markdown dest:       {output_base if args.flat else text_dir}")
    if args.symbols_view:
        print(f"  -> Symbols view dest:   {symbols_dir}")
    if args.extract_images:
        print(f"  -> Images destination:  {images_dir}")
    print("-" * 60)

    processed_count = 0
    rejected_count = 0
    dedup_count = 0
    total_words = 0
    total_symbols = 0
    total_images = 0
    used_stems: Set[str] = set()
    corpus_state = CorpusState()

    for fpath in files:
        stem = unique_stem(fpath, input_path, used_stems)
        status, words, s_words, imgs = extract_corpus_file(
            source_path=fpath,
            stem=stem,
            output_base=output_base,
            text_dir=text_dir,
            symbols_dir=symbols_dir,
            images_dir=images_dir,
            extract_images=args.extract_images,
            capture_vectors=args.capture_vectors,
            flat=args.flat,
            frontmatter=args.frontmatter,
            symbols_view=args.symbols_view,
            keep_references=args.keep_references,
            keep_boilerplate=args.keep_boilerplate,
            strip_exercises=args.strip_exercises,
            min_quality=args.min_quality,
            enable_dedup=args.enable_dedup,
            corpus_state=corpus_state,
        )
        if status == "ok":
            processed_count += 1
            total_words += words
            total_symbols += s_words
            total_images += imgs
        elif status == "rejected":
            rejected_count += 1
        elif status == "dedup":
            dedup_count += 1

    print("=" * 60)
    print("[OK] Ingestion Pipeline Complete (.md & .png only):")
    print(f"     Files Written:             {processed_count:,}")
    print(f"     Files Rejected (Quality):  {rejected_count:,}")
    print(f"     Files Skipped (Dedup):     {dedup_count:,}")
    print(f"     Total Corpus Words (.md):  {total_words:,}")
    if args.symbols_view:
        print(f"     Secondary Symbol Words:    {total_symbols:,}")
    print(f"     Total High-Signal PNGs:    {total_images:,}")


if __name__ == "__main__":
    main()