#!/usr/bin/env python3
"""Generate the Unicode text-segmentation and bidi tables used by java.text.

Reads the Unicode Character Database through Perl's Unicode::UCD so no data file
has to be vendored, and pins the database version for reproducible output.
"""
import argparse
import bisect
import json
import subprocess
from pathlib import Path

UNICODE_VERSION = '15.0.0'

PERL = r'''
use strict;
use warnings;
use Unicode::UCD qw(prop_invmap prop_invlist);
my %out = (version => Unicode::UCD::UnicodeVersion());
for my $p (@ARGV) {
    my ($list, $map, $format, $default) = prop_invmap($p);
    die "no data for $p" unless $list;
    $out{$p} = [$list, $map];
}
$out{WSegSpace} = [map { $_ + 0 } prop_invlist('WB=WSegSpace')];
print JSON::PP->new->canonical->encode(\%out);
'''

# Property values are mapped to compact integer codes shared with TextProperties.java.
GRAPHEME = {'Other': 0, 'CR': 1, 'LF': 2, 'Control': 3, 'Extend': 4, 'ZWJ': 5,
            'Regional_Indicator': 6, 'Prepend': 7, 'SpacingMark': 8, 'L': 9, 'V': 10,
            'T': 11, 'LV': 12, 'LVT': 13}
WORD = {'Other': 0, 'CR': 1, 'LF': 2, 'Newline': 3, 'Extend': 4, 'ZWJ': 5,
        'Regional_Indicator': 6, 'Format': 7, 'Katakana': 8, 'Hebrew_Letter': 9,
        'ALetter': 10, 'Single_Quote': 11, 'Double_Quote': 12, 'MidNumLet': 13,
        'MidLetter': 14, 'MidNum': 15, 'Numeric': 16, 'ExtendNumLet': 17,
        'WSegSpace': 18}
LINE = {'XX': 0, 'BK': 1, 'CR': 2, 'LF': 3, 'NL': 4, 'SP': 5, 'ZW': 6, 'WJ': 7, 'GL': 8,
        'CM': 9, 'ZWJ': 10, 'BA': 11, 'BB': 12, 'HY': 13, 'B2': 14, 'CL': 15, 'CP': 16,
        'EX': 17, 'IN': 18, 'NS': 19, 'OP': 20, 'QU': 21, 'IS': 22, 'NU': 23, 'PO': 24,
        'PR': 25, 'SY': 26, 'AL': 27, 'HL': 28, 'ID': 29, 'EB': 30, 'EM': 31, 'H2': 32,
        'H3': 33, 'JL': 34, 'JV': 35, 'JT': 36, 'RI': 37, 'AI': 38, 'SA': 39, 'CJ': 40,
        'SG': 41, 'CB': 42}
BIDI = {'L': 0, 'R': 1, 'EN': 3, 'ES': 4, 'ET': 5, 'AN': 6, 'CS': 7, 'B': 10, 'S': 11,
        'WS': 12, 'ON': 13, 'LRE': 14, 'LRO': 15, 'AL': 2, 'RLE': 16, 'RLO': 17, 'PDF': 18,
        'NSM': 8, 'BN': 9, 'LRI': 19, 'RLI': 20, 'FSI': 21, 'PDI': 22}
PICTOGRAPHIC = {'N': 0, 'Y': 1, 'No': 0, 'Yes': 1}

PROPERTIES = [
    ('GRAPHEME', 'Grapheme_Cluster_Break', GRAPHEME),
    ('WORD', 'Word_Break', WORD),
    ('LINE', 'Line_Break', LINE),
    ('BIDI', 'Bidi_Class', BIDI),
    ('PICTOGRAPHIC', 'Extended_Pictographic', PICTOGRAPHIC),
]

# Perl splits some standard values into tailored subsets; fold them back. Perl's
# horizontal-space tailoring merges WSegSpace with other blanks, so WSegSpace is
# taken from its own invlist below.
ALIASES = {
    'Grapheme_Cluster_Break': {'ExtPict_XX': 'Other'},
    'Word_Break': {'ExtPict_XX': 'Other', 'ExtPict_LE': 'ALetter', 'Perl_Tailored_HSpace': 'Other'},
}


def load(run_perl):
    names = [prop for _, prop, _ in PROPERTIES]
    data = json.loads(run_perl(['perl', '-MJSON::PP', '-e', PERL, *names]))
    if data['version'] != UNICODE_VERSION:
        raise SystemExit(f"Expected Unicode {UNICODE_VERSION}, got {data['version']}")
    return data


def ranges(entry, codes, aliases=None, overlay=None):
    starts, values = entry
    # Perl may serialise code points as strings.
    starts = [int(s) for s in starts]
    aliases = aliases or {}
    points = []
    for i, start in enumerate(starts):
        value = aliases.get(values[i], values[i])
        if value not in codes:
            raise SystemExit(f'Unmapped property value {value!r}')
        points.append((start, codes[value]))
    if overlay:
        # overlay: (inversion list, code); code points inside the list take that code.
        invlist, code = overlay
        invlist = [int(v) for v in invlist]
        base_starts = [s for s, _ in points]
        merged = []
        for b in sorted(set(base_starts) | set(invlist)):
            if b >= 0x110000:
                continue
            inside = bisect.bisect_right(invlist, b) % 2 == 1
            merged.append((b, code if inside else points[bisect.bisect_right(base_starts, b) - 1][1]))
        points = merged
    out = []
    for start, code in points:
        if out and out[-1][1] == code:
            continue
        out.append((start, code))
    return out


def pack(table):
    """Encodes (start, code) ranges as a string of start<<8|code ints, 4 chars per range.

    String constants keep the class file compact; each range is two UTF-16 units of
    start (high, low) plus one unit of code.
    """
    out = []
    for start, code in table:
        out.append(char(start >> 16) + char(start & 0xFFFF) + char(code))
    return out


def char(unit):
    # Unicode escapes are translated before lexing, so line terminators, quotes and
    # backslashes need ordinary string escapes.
    special = {0x0A: '\\n', 0x0D: '\\r', 0x22: '\\"', 0x5C: '\\\\'}
    return special.get(unit, f'\\u{unit:04x}')


def emit(data):
    """One class per property so each generated file stays small."""
    files = {}
    for name, prop, codes in PROPERTIES:
        overlay = (data['WSegSpace'], codes['WSegSpace']) if prop == 'Word_Break' else None
        table = ranges(data[prop], codes, ALIASES.get(prop), overlay)
        cls = 'TextTable' + ''.join(part.capitalize() for part in name.split('_'))
        units = pack(table)
        lines = [
            'package java.text;',
            '',
            f'// Generated Unicode {UNICODE_VERSION} {prop} ranges; see scripts/generate-text-properties.py.',
            f'// Each range is three chars: start code point (high, low) and the property code.',
            f'final class {cls} {{',
            f'    private {cls}() {{}}',
            '    static final String DATA =',
        ]
        for i in range(0, len(units), 8):
            lines.append('        "' + ''.join(units[i:i + 8]) + '"' + (' +' if i + 8 < len(units) else ';'))
        lines.append('}')
        files[cls] = '\n'.join(lines) + '\n'
    return files


NORMALIZATION_PERL = r'''
use strict;
use warnings;
use Unicode::UCD qw(prop_invmap prop_invlist);
my ($dl, $dm, $df, $dd) = prop_invmap('Decomposition_Mapping');
my ($tl, $tm) = prop_invmap('Decomposition_Type');
my ($cl, $cm) = prop_invmap('Canonical_Combining_Class');
my %out;
my @mappings;
for my $i (0 .. $#$dl) {
    my $value = $dm->[$i];
    next if !defined $value;
    next if !ref $value && ($value eq $dd || $value eq '<hangul syllable>');
    my $end = $i < $#$dl ? $dl->[$i + 1] - 1 : 0x10FFFF;
    for my $cp ($dl->[$i] .. $end) {
        # A single code point range maps each member to start-value + offset.
        my @target = ref $value ? @$value : ($value + ($cp - $dl->[$i]));
        push @mappings, [$cp, \@target];
    }
}
my @types;
for my $i (0 .. $#$tl) { push @types, [$tl->[$i] + 0, $tm->[$i]]; }
my @classes;
for my $i (0 .. $#$cl) { push @classes, [$cl->[$i] + 0, $cm->[$i] + 0]; }
$out{mappings} = \@mappings;
$out{types} = \@types;
$out{classes} = \@classes;
$out{exclusions} = [map { $_ + 0 } prop_invlist('Full_Composition_Exclusion')];
print JSON::PP->new->canonical->encode(\%out);
'''


def emit_normalization(run_perl):
    data = json.loads(run_perl(['perl', '-MJSON::PP', '-e', NORMALIZATION_PERL]))
    types = [(int(s), t) for s, t in data['types']]
    starts = [s for s, _ in types]

    def dtype(cp):
        return types[bisect.bisect_right(starts, cp) - 1][1]

    # Decompositions: canonical flag, code point, mapping. Encoded as a char string:
    # cp high, cp low, length | canonical << 15, then UTF-16 units of the mapping.
    units = []
    for cp, target in data['mappings']:
        cp = int(cp)
        canonical = dtype(cp) == 'Canonical'
        text = ''.join(chr(int(t)) for t in target).encode('utf-16-le')
        mapped = [int.from_bytes(text[k:k + 2], 'little') for k in range(0, len(text), 2)]
        units.append([cp >> 16, cp & 0xFFFF, len(mapped) | (0x8000 if canonical else 0)] + mapped)
    classes = []
    for start, value in data['classes']:
        if classes and classes[-1][1] == int(value):
            continue
        classes.append((int(start), int(value)))
    exclusions = [int(v) for v in data['exclusions']]

    lines = [
        'package java.text;',
        '',
        f'// Generated Unicode {UNICODE_VERSION} normalization data; see scripts/generate-text-properties.py.',
        'final class NormalizerData {',
        '    private NormalizerData() {}',
        '    // Per mapping: code point (high, low), length | 0x8000 when canonical, then UTF-16 units.',
        '    static final String DECOMPOSITIONS =',
    ]
    flat = [char(u) for row in units for u in row]
    for i in range(0, len(flat), 24):
        lines.append('        "' + ''.join(flat[i:i + 24]) + '"' + (' +' if i + 24 < len(flat) else ';'))
    lines.append('    // Canonical_Combining_Class ranges: start (high, low) and class.')
    lines.append('    static final String COMBINING_CLASSES =')
    flat = [char(u) for start, value in classes for u in (start >> 16, start & 0xFFFF, value)]
    for i in range(0, len(flat), 24):
        lines.append('        "' + ''.join(flat[i:i + 24]) + '"' + (' +' if i + 24 < len(flat) else ';'))
    lines.append('    // Full_Composition_Exclusion inversion list: alternating start and end+1.')
    lines.append('    static final int[] COMPOSITION_EXCLUSIONS = {')
    for i in range(0, len(exclusions), 8):
        lines.append('        ' + ' '.join(f'0x{v:X},' for v in exclusions[i:i + 8]))
    lines.append('    };')
    lines.append('}')
    return '\n'.join(lines) + '\n'


BLOCK_PERL = r'''
use strict;
use warnings;
use Unicode::UCD qw(prop_invmap);
my ($list, $map) = prop_invmap('Block');
print JSON::PP->new->canonical->encode([$list, $map]);
'''

# java.lang.Character.UnicodeBlock names that differ from the Unicode block names.
BLOCK_RENAMES = {
    'GREEK_AND_COPTIC': 'GREEK',
    'CYRILLIC_SUPPLEMENT': 'CYRILLIC_SUPPLEMENTARY',
    'COMBINING_DIACRITICAL_MARKS_FOR_SYMBOLS': 'COMBINING_MARKS_FOR_SYMBOLS',
}


def emit_blocks(run_perl):
    starts, names = json.loads(run_perl(['perl', '-MJSON::PP', '-e', BLOCK_PERL]))
    starts = [int(s) for s in starts]
    rows = []
    for i, name in enumerate(names):
        if name == 'No_Block':
            continue
        end = (starts[i + 1] - 1) if i + 1 < len(starts) else 0x10FFFF
        ident = name.upper().replace(' ', '_').replace('-', '_')
        rows.append((starts[i], end, BLOCK_RENAMES.get(ident, ident), name))
    lines = [
        'package java.lang;',
        '',
        f'// Generated Unicode {UNICODE_VERSION} blocks; see scripts/generate-text-properties.py.',
        'final class CharacterBlockTable {',
        '    private CharacterBlockTable() {}',
        '    // Block start and end code points, in order.',
        '    static final int[] RANGES = {',
    ]
    for i in range(0, len(rows), 6):
        lines.append('        ' + ' '.join(f'0x{s:X}, 0x{e:X},' for s, e, _, _ in rows[i:i + 6]))
    lines.append('    };')
    lines.append('    // Java constant names, then the Unicode names, for each range.')
    lines.append('    static final String[] NAMES = {')
    for _, _, ident, _ in rows:
        lines.append(f'        "{ident}",')
    lines.append('    };')
    lines.append('    static final String[] UNICODE_NAMES = {')
    for _, _, _, name in rows:
        lines.append(f'        "{name}",')
    lines.append('    };')
    lines.append('}')
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, default=Path('framework/java/text'))
    parser.add_argument('--lang-dir', type=Path, default=Path('framework/java/lang'))
    args = parser.parse_args()

    def run_perl(command):
        return subprocess.run(command, check=True, capture_output=True, text=True, timeout=120).stdout

    for cls, text in emit(load(run_perl)).items():
        # Bidi classes live next to java.lang.Character, which exposes them.
        directory = args.lang_dir if cls == 'TextTableBidi' else args.output_dir
        name = 'CharacterBidiTable' if cls == 'TextTableBidi' else cls
        path = directory / f'{name}.java'
        if cls == 'TextTableBidi':
            text = text.replace('package java.text;', 'package java.lang;').replace(
                'final class TextTableBidi', 'final class CharacterBidiTable').replace(
                'private TextTableBidi()', 'private CharacterBidiTable()')
        path.write_text(text, encoding='utf-8')
        print(f'Wrote {path}')
    path = args.lang_dir / 'CharacterBlockTable.java'
    path.write_text(emit_blocks(run_perl), encoding='utf-8')
    print(f'Wrote {path}')
    path = args.output_dir / 'NormalizerData.java'
    path.write_text(emit_normalization(run_perl), encoding='utf-8')
    print(f'Wrote {path}')


if __name__ == '__main__':
    main()
