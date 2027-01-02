"""Strip reviewed ROM tables and emit content-free, build-bound restoration maps.

Replacement values are private outputs of the shared C++ extractor, never
constants in this tool. Complete constant arrays and hash-pinned scalar native
fields have separate removal paths. Other compiled representations remain open.
"""
import hashlib
from pathlib import Path
import struct
import json
import re

from generate_material_metadata import load_specs, validate_byte_publication, validate_palette_pair, validate_strided_row
from native_fields import PROJECTIONS, block_plan, field_plan, load_profiles, material_field_coverage, symbol_offsets


# Keep the format capacity aligned with the native Builder parser. This bounds
# metadata size only; authentication and per-field validation are unchanged.
MAX_RESTORATION_FIELDS = 16384

def sha(data):
    return hashlib.sha256(data).digest()


def link_identity_fields(data):
    """Locate only non-runtime build identities in a bounded ARM64 Mach-O.

    An SDK/linker update can change these even when every instruction, data byte,
    import and deployment requirement is identical. The full remaining prefix is
    authenticated before normalization; this cannot conceal a code/data change.
    """
    if (len(data) < 32 or len(data) > 64 * 1024 * 1024 or
            struct.unpack_from('<II', data) != (0xfeedfacf, 0x100000c)):
        raise ValueError('Unsupported native link identity image')
    count, size = struct.unpack_from('<II', data, 16)
    end = 32 + size
    if not 0 < count <= 1024 or end > len(data):
        raise ValueError('Invalid link identity command extent')
    fields, cursor, signature = {}, 32, None

    def field(key, at, width):
        if key in fields:
            raise ValueError('Duplicate link identity field')
        fields[key] = (at, width)

    for _ in range(count):
        if cursor + 8 > end:
            raise ValueError('Truncated link identity command')
        command, length = struct.unpack_from('<II', data, cursor)
        if length < 8 or length % 8 or cursor + length > end:
            raise ValueError('Invalid link identity command length')
        if command == 0x1b:  # LC_UUID: linker's content-derived build identity.
            if length != 24:
                raise ValueError('Invalid UUID command')
            field('uuid', cursor + 8, 16)
        elif command == 0x32:  # LC_BUILD_VERSION: retain platform and minimum OS.
            if length != 32 or struct.unpack_from('<I', data, cursor + 8)[0] != 1 or \
                    struct.unpack_from('<II', data, cursor + 20) != (1, 3):
                raise ValueError('Unsupported native build-version shape')
            field('sdk', cursor + 16, 4)
            field('linker', cursor + 28, 4)
        elif command in (0xc, 0x80000018):  # Load or weak-load dylib.
            if length < 32 or struct.unpack_from('<I', data, cursor + 8)[0] != 24:
                raise ValueError('Unsupported dependency command shape')
            name = data[cursor + 24:cursor + length]
            stop = name.find(b'\0')
            if stop <= 0 or any(name[stop:]):
                raise ValueError('Invalid dependency name')
            try:
                identity = name[:stop].decode('utf-8')
            except UnicodeError as error:
                raise ValueError('Invalid dependency encoding') from error
            field('dependency:' + identity, cursor + 16, 4)
        elif command == 0x1d:
            if length != 16 or signature is not None:
                raise ValueError('Invalid link identity signature command')
            signature, signature_size = struct.unpack_from('<II', data, cursor + 8)
            if signature < end or signature + signature_size != len(data):
                raise ValueError('Invalid link identity signature extent')
        cursor += length
    if cursor != end or signature is None or not {'uuid', 'sdk', 'linker'} <= fields.keys():
        raise ValueError('Incomplete native link identity')
    return signature, fields


def normalize_link_identity(data, profile):
    """Pin link metadata only when all runtime and structural bytes agree.

    Profiles store hashes, UUIDs and platform version metadata, never code/data.
    The package is re-signed immediately afterward. An incompatible compiler or
    SDK fails closed; neither the baseline nor its executable hash is refreshed.
    """
    if (not isinstance(profile, dict) or set(profile) != {
            'image_size', 'signed_prefix_size', 'masked_prefix_sha256',
            'restored_prefix_sha256', 'fields'} or
            type(profile['image_size']) is not int or
            type(profile['signed_prefix_size']) is not int or
            any(not isinstance(profile[key], str) or not re.fullmatch('[0-9a-f]{64}', profile[key])
                for key in ('masked_prefix_sha256', 'restored_prefix_sha256')) or
            not isinstance(profile['fields'], dict)):
        raise ValueError('Invalid native link identity profile')
    if profile['image_size'] != len(data):
        raise ValueError('Game binary is %d bytes; the frozen build is %d. See "When a check fails" '
                         'in docs/BUILDING.md' % (len(data), profile['image_size']))
    signature, fields = link_identity_fields(data)
    if signature != profile['signed_prefix_size'] or fields.keys() != profile['fields'].keys():
        raise ValueError('Native link identity layout changed')
    masked, out = bytearray(data[:signature]), bytearray(data)
    for key, (at, width) in fields.items():
        value = profile['fields'][key]
        if width == 16:
            if not isinstance(value, str) or not re.fullmatch('[0-9a-f]{32}', value):
                raise ValueError('Invalid native UUID identity')
            encoded = bytes.fromhex(value)
        else:
            if type(value) is not int or not 0 <= value <= 0xffffffff:
                raise ValueError('Invalid native version identity')
            encoded = struct.pack('<I', value)
        masked[at:at + width] = bytes(width)
        out[at:at + width] = encoded
    if sha(masked).hex() != profile['masked_prefix_sha256']:
        raise ValueError('Native runtime bytes differ from the frozen identity profile')
    if sha(out[:signature]).hex() != profile['restored_prefix_sha256']:
        raise ValueError('Canonical native link prefix does not match its frozen hash')
    return bytes(out)


def layout(data):
    if len(data) < 32 or struct.unpack_from('<II', data) != (0xfeedfacf, 0x100000c):
        raise ValueError('Restoration requires the reviewed ARM64 Mach-O profile')
    commands, size = struct.unpack_from('<II', data, 16)
    end = 32 + size
    if end > len(data) or commands > 1024:
        raise ValueError('Invalid Mach-O command extent')
    cursor, signature, sections = 32, None, []
    for _ in range(commands):
        if cursor + 8 > end:
            raise ValueError('Truncated Mach-O command')
        command, length = struct.unpack_from('<II', data, cursor)
        if length < 8 or cursor + length > end:
            raise ValueError('Invalid Mach-O command length')
        if command == 0x1d:
            if length != 16 or signature is not None:
                raise ValueError('Invalid or duplicate signature command')
            signature, signature_size = struct.unpack_from('<II', data, cursor + 8)
            if signature < end or signature + signature_size != len(data):
                raise ValueError('Unreviewed Mach-O signature placement')
        if command == 0x19:
            if length < 72:
                raise ValueError('Truncated segment command')
            count = struct.unpack_from('<I', data, cursor + 64)[0]
            if length != 72 + count * 80:
                raise ValueError('Invalid segment section extent')
            for index in range(count):
                at = cursor + 72 + index * 80
                name = data[at:at + 16].rstrip(b'\0')
                section_size = struct.unpack_from('<Q', data, at + 40)[0]
                offset = struct.unpack_from('<I', data, at + 48)[0]
                flags = struct.unpack_from('<I', data, at + 64)[0]
                if name in (b'__const', b'__literal4', b'__literal8', b'__literal16'):
                    if flags & 0x80000400 or offset < end or offset + section_size > len(data):
                        raise ValueError('Material candidate is not a bounded constant section')
                    sections.append((offset, offset + section_size))
        cursor += length
    if cursor != end or signature is None:
        raise ValueError('Missing signature or incomplete Mach-O command traversal')
    return signature, sections


def read_materials(spec_path, private_folder):
    specs, recipe = load_specs(spec_path)
    values = []
    for spec in specs:
        value = (Path(private_folder) / (spec['id'] + '.bin')).read_bytes()
        if len(value) != spec['count'] * spec['native_width'] or sha(value).hex() != spec['native_sha256']:
            raise ValueError('Private material input does not match reviewed recipe: ' + spec['id'])
        values.append(value)
    doc = json.loads(Path(spec_path).read_text())
    profiles = load_profiles(Path(spec_path).with_name(doc['compiled_fields']), specs) if 'compiled_fields' in doc else None
    return bytes.fromhex(recipe), values, [row['native_representation'] for row in specs], specs, profiles


def material_probes(materials, representations, specs=None):
    """Byte identity is useful for arrays, not individual reviewed scalars.

    A single item/song identity also occurs in unrelated native instructions,
    format metadata and hashes. Those occurrences do not establish provenance.
    Singleton reviewed_fields recipes and scalar generated-block inputs instead
    require complete, authenticated value coverage below and a source/compiled-
    owner review of their copies. Generated blocks still require whole removal.
    This exception does not clear any source or unresolved compiled structure.
    """
    if len(materials) != len(representations) or (specs is not None and len(specs) != len(materials)):
        raise ValueError('Material probe metadata extent mismatch')
    return [(index, value) for index, (value, representation) in
            enumerate(zip(materials, representations)) if representation != 'generated_native_block' and not (
                representation in ('reviewed_fields', 'generated_block_input') and specs is not None and
                specs[index]['count'] == 1)]


def code_signature_hash_intervals(data):
    """Recognize only recomputed page digests, never arbitrary signature bytes.

    Format reference: Apple's xnu/osfmk/kern/cs_blobs.h CodeDirectory and
    SuperBlob. This independently written reader accepts the current ad-hoc
    SHA-256 profile. Normalizing link identities can invalidate page zero before
    re-signing; an unmatched hash is never admitted, even in that case.
    """
    if data[:4] != b'\xcf\xfa\xed\xfe':
        return []
    signature, _ = layout(data)
    if len(data) - signature < 12:
        return []
    magic, size, count = struct.unpack_from('>3I', data, signature)
    if magic != 0xfade0cc0 or not 1 <= count <= 16 or not 12+8*count <= size <= len(data)-signature:
        return []
    blobs, directory = [], None
    for i in range(count):
        kind, offset = struct.unpack_from('>II', data, signature+12+i*8)
        if offset < 12+8*count or offset+8 > size:
            return []
        start = signature+offset
        blob_magic, length = struct.unpack_from('>II', data, start)
        if length < 8 or offset+length > size or any(start < b and a < start+length for a,b in blobs):
            return []
        blobs.append((start,start+length))
        if kind == 0:
            if directory is not None or blob_magic != 0xfade0c02:
                return []
            directory = (start,length)
    if directory is None or directory[1] < 88:
        return []
    start, length = directory
    version, flags, hashes, identifier, specials, pages, limit = struct.unpack_from('>7I',data,start+8)
    hash_size, hash_type, platform, exponent = data[start+36:start+40]
    if (version != 0x20400 or flags != 2 or hash_size != 32 or hash_type != 2 or platform != 0 or
            exponent not in (12,14) or limit != signature or
            pages != (limit+(1<<exponent)-1)//(1<<exponent) or
            not 88 <= identifier < hashes-specials*32 or hashes+pages*32 != length or
            b'\0' not in data[start+identifier:start+hashes-specials*32] or
            any(data[start+40:start+64])):
        return []
    result = []
    for i in range(pages):
        at = start+hashes+i*32
        page = data[i*(1<<exponent):min((i+1)*(1<<exponent),limit)]
        if sha(page) == data[at:at+32]:
            result.append((at,at+32))
    return result


def load_artifact_probe_reviews(path, root, specs, builder_icon):
    """Admit hash-bound incidental matches in icons, FFmpeg and movie weights.

    Game executables and material recipes remain subject to stripping. The
    separately built FFmpeg artifacts and their upstream source archive can
    share short/repetitive values with game tables. Review pins the complete
    artifact, build recipe and every match, never a path alone. Both binaries
    are built from pinned FFmpeg sources without any game input. The four
    unaligned triples in the film filter span independently checked FP16
    coefficients. Only the exact pinned conversion and offsets are accepted.
    """
    doc = json.loads(Path(path).read_text())
    if set(doc) != {'schema', 'artifacts', 'source_icon'} or doc['schema'] != 2:
        raise ValueError('Invalid artifact probe review schema')
    # Both icons have their own digest and exact compressed-byte matches.
    # Only the release icon is accepted by the archive verifier.
    if sha(builder_icon).hex() == doc['source_icon']['sha256']:
        doc['artifacts']['Contents/Resources/BuilderIcon.icns'] = doc['source_icon']
    identities = {row['id'] for row in specs}
    converter = json.loads((Path(root) / 'config/ffmpeg.json').read_text())
    archive = 'Contents/Resources/FFmpeg/ffmpeg-' + converter['version'] + '.tar.xz'
    for name, row in doc['artifacts'].items():
        target = Path(name)
        helper = name == 'Contents/Helpers/ffmpeg'
        decoder = name == 'Contents/Frameworks/ff6-hca.dylib'
        weights = name == 'Contents/Resources/FMV4x.mlmodelc/weights/weight.bin'
        if weights:
            from movie_model import FILES
            if (row['sha256'] != FILES['weights/weight.bin'] or
                    set(row['producers']) != {'tools/build_movie_model.py', 'tools/movie_model.py'} or
                    len(row['matches']) != 4 or
                    any(m['length'] != 3 or m['offset'] % 2 != 1 for m in row['matches'])):
                raise ValueError('Movie coefficient review does not match pinned conversion')
        source = name == archive
        icon = target.parts[:2] == ('Contents', 'Resources') and target.suffix == '.icns'
        if (source and row['sha256'] != converter['sha256']) or ((helper or source) and
                set(row['producers']) != {'tools/build_ffmpeg.py'}):
            raise ValueError('Converter artifact review does not match pinned source/recipe')
        if decoder and set(row['producers']) != {
                'tools/build_ffmpeg.py', 'src/hca_decoder.cpp', 'include/ff6/hca_decoder.hpp'}:
            raise ValueError('HCA decoder review does not match the bridge and recipe')
        fields = {'sha256', 'producers', 'matches', 'evidence'}
        if helper and 'alternate_sha256' in row:
            # The two reviewed SDK builds must match the same probe offsets.
            fields.add('alternate_sha256')
            if not re.fullmatch('[0-9a-f]{64}', row['alternate_sha256']):
                raise ValueError('Invalid alternate converter digest')
        if (target.is_absolute() or '..' in target.parts or
                not (icon or helper or source or decoder or weights) or
                set(row) != fields or
                not re.fullmatch('[0-9a-f]{64}', row['sha256']) or
                not row['producers'] or not row['matches'] or
                not isinstance(row['evidence'], str) or not row['evidence'].strip()):
            raise ValueError('Invalid artifact probe review')
        for producer, expected in row['producers'].items():
            source = Path(producer)
            if (source.is_absolute() or '..' in source.parts or
                    (source.suffix not in ('.cpp', '.mm', '.py') and producer != 'include/ff6/hca_decoder.hpp') or
                    not re.fullmatch('[0-9a-f]{64}', expected) or
                    sha((Path(root) / source).read_bytes()).hex() != expected):
                raise ValueError('Artifact producer review is stale')
        for match in row['matches']:
            if (set(match) != {'material', 'offset', 'length'} or
                    match['material'] not in identities or type(match['offset']) is not int or
                    match['offset'] < 0 or type(match['length']) is not int or
                    not 1 <= match['length'] <= (8 if helper or decoder else 4)):
                raise ValueError('Invalid incidental artifact match review')
    return doc['artifacts']


def check_artifact_probe_matches(name, data, matches, reviews):
    hashes = code_signature_hash_intervals(data) if matches else []
    matches = [m for m in matches if not any(a <= m['offset'] and
        m['offset']+m['length'] <= b for a,b in hashes)]
    review = reviews.get(name)
    if review is not None:
        if sha(data).hex() not in (review['sha256'], review.get('alternate_sha256')) or matches != review['matches']:
            raise ValueError('Artifact match review is stale: ' + name)
    elif matches:
        raise ValueError('Unreviewed original-material byte match: ' + name)


def check_restoration_format_matches(data, matches, generated):
    """Classify only full format words in this build's authenticated field map.

    Source element index/count, fixed-point/bitfield shifts, width, source
    stride and projection IDs are metadata, not extracted values. Their
    concatenation can equal a short original table incidentally. Require exact
    bytes from write_map's current authenticated plan. Admit complete words
    wholly within index/count, the shift pair, or the final three representation
    words. Shift-pair matches additionally require a plain unit-scale conversion
    with no additive operand and valid widths. Hashes, ranges, material IDs,
    multipliers/addends and cross-boundary/partial-word matches remain rejected.
    The destination/width pair of an authenticated AdvSIMD structure-load field
    is also fixed ISA metadata, with its entire projection contract validated.
    This does not exempt any executable or weaken native content stripping.
    """
    if (data != generated or len(data) < 124 or data[:8] != b'FF6RST03' or
            struct.unpack_from('<I', data, 8)[0] != 3):
        raise ValueError('Restoration map differs from current generated proof')
    ranges = struct.unpack_from('<I', data, 12)[0]
    fields = struct.unpack_from('<I', data, 120)[0]
    start = 124 + ranges * 8
    if not 0 < ranges <= 4096 or fields > MAX_RESTORATION_FIELDS or start + fields * 44 != len(data):
        raise ValueError('Invalid restoration metadata extent')
    for match in matches:
        at, length = match['offset'], match['length']
        if (type(at) is not int or type(length) is not int or at < start or
                at % 4 or length not in (4, 8, 12) or at + length > len(data)):
            raise ValueError('Original-material match outside reviewed restoration format words')
        position = (at - start) % 44
        metadata = ((8 <= position and position + length <= 16) or
                    (32 <= position and position + length <= 44))
        if 24 <= position and position + length <= 32:
            row = at - position
            _, _, _, _, multiplier, addend, divisor, destination, width, _, projection = struct.unpack_from('<IIIIIiIIIII', data, row)
            metadata = (multiplier == 1 and addend == 0 and projection == 0 and
                        divisor <= 16 and 0 < width <= 24 and destination <= 32-width)
        if position == 28 and length == 8:
            row = at - position
            _, _, _, count, multiplier, addend, divisor, destination, width, stride, projection = struct.unpack_from('<IIIIIiIIIII', data, row)
            # LD1/LD2/LD3/LD4's four-bit operation selector occupies bits 12..15
            # regardless of the extracted interleave count. This exact pair
            # contains no selected source value or arithmetic adjustment.
            metadata = ((count, multiplier, addend, divisor, destination, width, stride, projection) ==
                        (1, 1, 0, 0, 12, 4, 1, PROJECTIONS['structure_load_opcode']))
        if not metadata:
            raise ValueError('Original-material match outside reviewed restoration format words')


def compressed_unwind_function_entries(data, symbols):
    """Authenticate linker-owned function records, never code or constant data.

    Mach-O compact_unwind_encoding.h defines these as a 24-bit function offset
    and an 8-bit encoding index. Short byte probes can span adjacent records.
    Require a bounded compressed-page format and independently known native
    symbol starts for every record. Encodings, padding, LSDA data and all other
    sections are deliberately outside the returned intervals.
    """
    signature, _ = layout(data)
    commands, size = struct.unpack_from('<II', data, 16)
    cursor, text, unwind = 32, None, None
    for _ in range(commands):
        command, length = struct.unpack_from('<II', data, cursor)
        if command == 0x19:
            segment = data[cursor+8:cursor+24].rstrip(b'\0')
            base, _, file_offset, _ = struct.unpack_from('<QQQQ', data, cursor+24)
            for index in range(struct.unpack_from('<I', data, cursor+64)[0]):
                at = cursor+72+index*80
                name = data[at:at+16].rstrip(b'\0')
                if name not in (b'__text', b'__unwind_info'):
                    continue
                address, extent = struct.unpack_from('<QQ', data, at+32)
                offset = struct.unpack_from('<I', data, at+48)[0]
                flags = struct.unpack_from('<I', data, at+64)[0]
                if (segment != b'__TEXT' or data[at+16:at+32].rstrip(b'\0') != segment or
                        file_offset != 0 or address-base != offset or offset < 32+size or
                        offset+extent > signature or not extent):
                    raise ValueError('Unreviewed native unwind section placement')
                if name == b'__text':
                    if text is not None or not flags & 0x80000400:
                        raise ValueError('Unreviewed native text section')
                    text = (offset,offset+extent)
                else:
                    if unwind is not None or flags != 0 or extent > 4*1024*1024:
                        raise ValueError('Unreviewed native unwind section')
                    unwind = (offset,offset+extent)
        cursor += length
    if unwind is None:
        return []
    if text is None or not (text[1] <= unwind[0] or unwind[1] <= text[0]):
        raise ValueError('Native unwind overlaps or lacks code')
    start, stop = unwind
    extent = stop-start
    def bounded(offset, count, width):
        if offset < 28 or offset % 4 or not 0 <= count <= 65536 or offset+count*width > extent:
            raise ValueError('Invalid compact unwind table extent')
    if extent < 28:
        raise ValueError('Truncated compact unwind header')
    version, common, common_count, personality, personalities, index, count = struct.unpack_from('<7I',data,start)
    if version != 1 or not 1 <= common_count <= 256 or personalities > 3 or not 2 <= count <= 65536:
        raise ValueError('Unsupported compact unwind index')
    bounded(common,common_count,4); bounded(personality,personalities,4); bounded(index,count,12)
    prefix_end = max(common+common_count*4,personality+personalities*4,index+count*12)
    rows = [struct.unpack_from('<III',data,start+index+i*12) for i in range(count)]
    if rows[-1][1] != 0 or any(a[0] >= b[0] for a,b in zip(rows,rows[1:])):
        raise ValueError('Invalid compact unwind sentinel/order')
    starts = set(symbols.values())
    intervals, pages = [], []
    for row, following in zip(rows,rows[1:]):
        base,page,lsda = row
        if (page < prefix_end or page % 4 or page+12 > extent or
                not text[0] <= base < min(following[0],text[1]) or following[0] > text[1]+1 or
                lsda < prefix_end or following[2] < lsda or (following[2]-lsda) % 8 or
                following[2] > page):
            raise ValueError('Invalid compact unwind page/index')
        kind, entries, entry_count, encodings, encoding_count = struct.unpack_from('<IHHHH',data,start+page)
        if (kind != 3 or entries < 12 or entries % 4 or not 1 <= entry_count <= 1021 or
                encodings < entries+entry_count*4 or encodings % 4 or common_count+encoding_count > 256 or
                encodings+encoding_count*4 > 4096 or page+encodings+encoding_count*4 > extent):
            raise ValueError('Unsupported compressed unwind page')
        end = page+encodings+encoding_count*4
        if any(page < old_end and old_start < end for old_start,old_end in pages):
            raise ValueError('Overlapping compact unwind pages')
        pages.append((page,end))
        previous = None
        for i in range(entry_count):
            value = struct.unpack_from('<I',data,start+page+entries+i*4)[0]
            function = base+(value & 0xffffff)
            # Apple's linker may place the final sentinel one byte beyond the
            # text extent. It is a range marker, never a function or admitted
            # byte interval; every actual function must still start in text.
            if (function % 4 or function not in starts or not base <= function < min(following[0],text[1]) or
                    (previous is None and function != base) or
                    (previous is not None and function <= previous) or value >> 24 >= common_count+encoding_count):
                raise ValueError('Unwind record lacks its native function or encoding')
            previous = function
        intervals.append((start+page+entries,start+page+entries+entry_count*4))
    return intervals


def chained_fixup_segment_metadata(data, *, rebase_tails=None, rebases=None):
    """Validate pointer-format/segment-offset fields against Mach-O segments.

    Apple's mach-o/fixup-chains.h defines these linker-owned fields. Only their
    ten bytes qualify; page starts, imports, pointer payloads and adjacent bytes
    never do. This bounded 64-bit offset profile rejects other chain formats.
    Optional outputs identify unaligned tails and authenticated rebase targets
    in the game template. They do not extend the Builder metadata intervals.
    """
    signature, _ = layout(data)
    commands, command_bytes = struct.unpack_from('<II', data, 16)
    cursor, segments, fixups = 32, [], None
    image_info = set()
    cstrings = []
    for _ in range(commands):
        command, length = struct.unpack_from('<II', data, cursor)
        if command == 0x19:
            name = data[cursor+8:cursor+24].rstrip(b'\0')
            vm, vm_size, file, file_size = struct.unpack_from('<QQQQ',data,cursor+24)
            limit = len(data) if name == b'__LINKEDIT' else signature
            if file_size and (file > limit or file_size > limit-file):
                raise ValueError('Fixup owner segment exceeds signed image')
            segments.append((name,vm,vm_size,file,file_size))
            if rebase_tails is not None and name == b'__TEXT':
                for index in range(struct.unpack_from('<I',data,cursor+64)[0]):
                    section = cursor+72+80*index
                    if data[section:section+16].rstrip(b'\0') == b'__cstring':
                        extent,pos = struct.unpack_from('<QI',data,section+40)
                        flags = struct.unpack_from('<I',data,section+64)[0]
                        if flags&0xff==2 and file<=pos<=pos+extent<=file+file_size:
                            cstrings.append((pos,pos+extent))
            if rebase_tails is not None and name == b'__DATA_CONST':
                for index in range(struct.unpack_from('<I', data, cursor+64)[0]):
                    section = cursor + 72 + 80*index
                    if data[section:section+16].rstrip(b'\0') == b'__objc_imageinfo':
                        size, pos = struct.unpack_from('<QI', data, section+40)
                        if size == 8 and file <= pos <= file+file_size-8:
                            image_info.add(pos)
        elif command == 0x80000034:
            if fixups is not None or length != 16:
                raise ValueError('Invalid chained-fixups command')
            fixups = struct.unpack_from('<II',data,cursor+8)
        cursor += length
    if fixups is None:
        return []
    offset, extent = fixups
    owners = [s for s in segments if s[0] == b'__LINKEDIT']
    texts = [s for s in segments if s[0] == b'__TEXT']
    if (len(owners)!=1 or len(texts)!=1 or texts[0][3]!=0 or
            not 28 <= extent <= 4*1024*1024 or offset < 32+command_bytes or
            offset < owners[0][3] or offset+extent > owners[0][3]+owners[0][4] or
            offset+extent > signature):
        raise ValueError('Unbounded chained-fixups payload')
    version, starts, imports, names, count, import_format, name_format = struct.unpack_from('<7I',data,offset)
    if (version!=0 or import_format!=1 or name_format!=0 or
            not 28 <= starts < imports <= names < extent or starts%4 or imports%4 or
            count > 65536 or imports+count*4 != names):
        raise ValueError('Unsupported chained-fixups header')
    start = offset+starts
    n = struct.unpack_from('<I',data,start)[0]
    if n!=len(segments) or not 0<n<=1024 or starts+4+4*n > imports:
        raise ValueError('Chained-fixups segment directory differs')
    intervals, records = [], []
    for i, (name,vm,vm_size,file,file_size) in enumerate(segments):
        relative = struct.unpack_from('<I',data,start+4+4*i)[0]
        if not relative:
            continue
        at = start+relative
        if relative < 4+4*n or relative%4 or at+22 > offset+imports:
            raise ValueError('Invalid fixup segment record')
        size,page,kind,displacement,max_pointer,pages = struct.unpack_from('<IHHQIH',data,at)
        if (kind!=6 or page not in (4096,16384) or max_pointer!=0 or
                not pages or size!=22+2*pages or at+size > offset+imports or
                any(at<end and begin<at+size for begin,end in records) or
                name in (b'__TEXT',b'__LINKEDIT',b'__PAGEZERO') or not file_size or
                vm_size < file_size or vm < texts[0][1] or displacement!=vm-texts[0][1] or
                pages!=(file_size+page-1)//page):
            raise ValueError('Chained-fixups owner/format differs')
        for j in range(pages):
            first = struct.unpack_from('<H',data,at+22+2*j)[0]
            if first==65535:
                continue
            if first%4 or first>=page or j*page+first+8 > file_size:
                raise ValueError('Chained-fixup first pointer lies outside its page')
            if (rebase_tails is None and rebases is None) or name not in (b'__DATA', b'__DATA_CONST'):
                continue
            # DYLD_CHAINED_PTR_64_OFFSET. Follow the actual page chain, not
            # pointer-shaped bytes elsewhere. A 16-byte stride can put six
            # bytes of linker metadata next to the first two zero bytes of
            # a null field or the version of the ObjC image-info section.
            slot = file + j*page + first
            stop = min(file + file_size, file + (j+1)*page)
            while True:
                if slot + 8 > stop:
                    raise ValueError('Chained pointer crosses its page')
                word = struct.unpack_from('<Q', data, slot)[0]
                stride = (word >> 51) & 0xfff
                step = stride * 4
                # No bind, high byte or reserved bits on a plain image offset.
                if rebases is not None and slot % 8 == 0 and (word >> 36) == (stride << 15):
                    rebases[slot] = word & ((1 << 36) - 1)
                if not step:
                    break
                if step < 8:
                    raise ValueError('Overlapping chained pointers')
                target = word & ((1 << 36) - 1)
                # SDL's GL and software renderer names and Vulkan loader
                # labels can move across address boundaries at link time.
                # Require the actual chain target and a complete __cstring.
                dependency_string = any(
                    begin<=target<end and (target==begin or data[target-1]==0) and
                    any(target+len(value)<=end and data[target:target+len(value)]==value
                        for value in (b'opengl\0',b'software\0',b'libMoltenVK.dylib\0',
                                      b'VK_LAYER_KHRONOS_validation\0'))
                    for begin,end in cstrings)
                data_target = target%4==0 and any(
                    segment==b'__DATA' and base<=texts[0][1]+target<base+length
                    for segment,base,_,_,length in segments)
                if (rebase_tails is not None and slot % 8 == 0 and step == 16 and slot + 16 <= stop and
                        (word >> 36) == (4 << 15) and (data_target or dependency_string) and
                        (data[slot+8:slot+16] == bytes(8) or
                         (slot+8 in image_info and data[slot+8:slot+12] == bytes(4)))):
                    rebase_tails.add(slot+2)
                slot += step
        records.append((at,at+size))
        intervals.append((at+6,at+16))
    return intervals


def extraction_spec_scalar_intervals(data, specs, symbols, sections):
    """Authenticate generated recipe coordinates, sizes and element widths.

    The ARM64 C++ layout is compile-time checked by rom_material.cpp. Only
    each record's five numeric format fields qualify; pointers, hashes, spans,
    container descriptors, padding and neighboring records never qualify.
    This is format validation, not a byte/hash allowlist for game material.
    """
    symbol = '__ZN3ff612_GLOBAL__N_114material_specsE'
    if symbol not in symbols:
        return []
    start = symbols[symbol]
    stride, prefix, extent = 168, 16, 20
    if (type(start) is not int or start < 0 or start % 8 or
            not 0 < len(specs) <= 4096 or
            not any(a <= start and start + stride*len(specs) <= z for a,z in sections)):
        raise ValueError('Invalid generated material-spec layout')
    intervals = []
    for index, row in enumerate(specs):
        keys = ('offset', 'count', 'source_width', 'native_width', 'source_count')
        if (any(type(row.get(k)) is not int or not 0 <= row[k] < 2**32 for k in keys) or
                row['count'] == 0 or row['source_count'] == 0 or
                row['source_width'] not in (1,2) or row['native_width'] not in (1,4)):
            raise ValueError('Invalid generated material-spec fields')
        at = start + index*stride + prefix
        expected = struct.pack('<5I', *(row[k] for k in keys))
        if data[at:at+extent] != expected:
            raise ValueError('Generated material-spec fields differ from recipes')
        intervals.append((at,at+extent))
    return intervals


def objc_instance_extent_metadata(data, symbols):
    """Authenticate the two compiler-owned class instance extent words.

    Adding GUI properties can make instanceStart/instanceSize incidentally equal
    a short game table. Require the Objective-C class/ivar symbols, bounded ABI
    sections and the full independent ivar extent calculation. No game data,
    method code, strings, pointers or neighboring metadata is admitted.
    """
    sections = {}
    cursor = 32
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        command, length = struct.unpack_from('<II', data, cursor)
        if command == 0x19:
            for i in range(struct.unpack_from('<I', data, cursor + 64)[0]):
                at = cursor + 72 + i * 80
                name = data[at:at+16].rstrip(b'\0')
                extent = struct.unpack_from('<Q', data, at+40)[0]
                offset = struct.unpack_from('<I', data, at+48)[0]
                if name in (b'__objc_const', b'__objc_ivar'):
                    if offset + extent > len(data):
                        raise ValueError('Unbounded Objective-C metadata section')
                    sections[name] = (offset, offset + extent)
        cursor += length
    def bounded(name, at, size):
        start, end = sections.get(name, (0, 0))
        return start <= at and at + size <= end
    # Pinned arm64 chained-rebase target field; all decoded targets must also
    # equal independently resolved symbols in the appropriate bounded section.
    def pointer(at):
        return struct.unpack_from('<Q', data, at)[0] & ((1 << 36) - 1)
    result = []
    for name, at in symbols.items():
        prefix = '__OBJC_CLASS_RO_$_'
        if not name.startswith(prefix):
            continue
        owner = name[len(prefix):]
        table = symbols.get('__OBJC_$_INSTANCE_VARIABLES_' + owner)
        if table is None or not bounded(b'__objc_const', at, 72) or not bounded(b'__objc_const', table, 8):
            continue
        start, end, reserved = struct.unpack_from('<III', data, at + 4)
        stride, count = struct.unpack_from('<II', data, table)
        if (reserved or stride != 32 or not 1 <= count <= 256 or
                pointer(at + 48) != table or not bounded(b'__objc_const', table, 8 + count * stride)):
            continue
        slots = {value for key, value in symbols.items() if key.startswith('_OBJC_IVAR_$_' + owner + '.')}
        extents = []
        for i in range(count):
            entry = table + 8 + i * stride
            slot = pointer(entry)
            alignment, size = struct.unpack_from('<II', data, entry + 24)
            if slot not in slots or not bounded(b'__objc_ivar', slot, 4) or alignment > 4 or size not in (1, 2, 4, 8, 16):
                break
            offset = struct.unpack_from('<I', data, slot)[0]
            if offset % (1 << alignment) or offset < start or offset + size > end:
                break
            extents.append((offset, offset + size))
        if (len(extents) == count == len(slots) and min(a for a, _ in extents) == start and
                (max(b for _, b in extents) + 7) // 8 * 8 == end):
            result.append((at + 4, at + 12))
    return result


def coreaudio_pcm_format_intervals(data, symbols, sections):
    """Authenticate the CAF reader's standard stereo signed-16-bit PCM format.

    Check the six AudioStreamBasicDescription fields against both loads and
    their destination stores in CafStream. The linker can pool these literals
    separately. Keep every intervening byte outside the two verified ranges.
    """
    symbol = '__ZN3ff612_GLOBAL__N_19CafStreamC1ERKNSt3__14__fs10filesystem4pathERKNS_17StreamedMusicInfoEPKNS_14PixelMusicFileE'
    # First page load in the indexed CAF constructor for this pinned build.
    pcm = 0x2cc
    base = symbols.get(symbol)
    if base is None or base < 0 or base + pcm + 24 > len(data):
        return []
    def load(offset, opcode, scale):
        at = base + offset
        page, instruction = struct.unpack_from('<II', data, at)
        if page & 0x9f00001f != 0x90000008 or instruction & 0xffc003ff != opcode:
            return -1
        immediate = ((page >> 29) & 3) | (((page >> 5) & 0x7ffff) << 2)
        if immediate & 0x100000:
            immediate -= 0x200000
        return (at & ~4095) + immediate * 4096 + ((instruction >> 10) & 4095) * scale
    begin, tail = load(pcm, 0x3dc00100, 16), load(pcm + 12, 0xfd400100, 8)
    # kAudioFormatLinearPCM, signed+packed flags, bytes/packet, frames/packet,
    # bytes/frame and stereo channels. Rate and bit depth are outside this pool.
    expected = struct.pack('<6I', int.from_bytes(b'lpcm', 'big'), 12, 4, 1, 4, 2)
    # STUR Q0,[SP,#16] and STR D0,[SP,#32] write adjacent fields
    # regardless of the relative positions of their literal sources.
    if (begin < 0 or tail < 0 or not (begin + 16 <= tail or tail + 8 <= begin) or
            struct.unpack_from('<I', data, base + pcm + 8)[0] != 0x3c8103e0 or
            struct.unpack_from('<I', data, base + pcm + 20)[0] != 0xfd0013e0):
        return []
    parts = [(begin, expected[:16]), (tail, expected[16:])]
    for start, value in parts:
        end = start + len(value)
        if not any(a <= start and end <= b for a, b in sections) or data[start:end] != value:
            return []
    return [(start, start + len(value)) for start, value in parts]


def check_extraction_group_matches(data, matches, specs, symbols):
    """Identify incidental equality inside generated extraction-layout metadata.

    Recipe offsets/counts/widths, group cardinalities, bit positions, native-copy
    ABI, palette representation and admitted numbered-cell format
    fields describe extraction, not game values. Require the exact generator-owned
    symbol in a constant section and every generated word. This
    rule never admits instructions, extracted values, hashes or nearby bytes.
    The caller supplies validated recipes and symbols from the current image.
    Four-byte coincidences inside independently validated compact-unwind
    function records are also metadata, including cross-record byte matches.
    """
    _, sections = layout(data)
    intervals = extraction_spec_scalar_intervals(data, specs, symbols, sections)
    intervals += coreaudio_pcm_format_intervals(data, symbols, sections)
    for row in specs:
        if row['transform'] not in ('grouped_equal_unsigned', 'unsigned_bit_fields', 'arm64_number_choice',
                                    'arm64_banked_word_copy', 'arm64_strided_row_fragment', 'palette_group_index',
                                    'palette_pair_value', 'arm64_palette_boolean_value', 'arm64_palette_boolean_result', 'arm64_palette_optional_search',
                                    'arm64_inline_byte_append', 'arm64_stack_byte_argument'):
            continue
        groups = row['groups']
        if row['transform'] == 'grouped_equal_unsigned':
            if (len(groups) != row['count'] or not groups or
                    any(type(n) is not int or not 1 <= n <= 65536 for n in groups) or
                    sum(groups) != row['source_count']):
                raise ValueError('Invalid shared-group extraction metadata')
        elif row['transform'] == 'unsigned_bit_fields':
            if (type(row['count']) is not int or not 1 <= row['count'] <= 65536 or
                    type(row['source_count']) is not int or row['source_count'] != row['count'] or
                    type(row['source_width']) is not int or row['source_width'] not in (1, 2) or
                    type(row['native_width']) is not int or row['native_width'] != 4 or
                    len(groups) != row['count'] * 2 or
                    any(type(n) is not int for n in groups) or
                    any(shift < 0 or width < 1 or shift + width > row['source_width'] * 8
                        for shift, width in zip(groups[::2], groups[1::2]))):
                raise ValueError('Invalid bit-field extraction metadata')
        elif row['transform'] in ('arm64_inline_byte_append', 'arm64_stack_byte_argument'):
            validate_byte_publication(row)
        elif row['transform'] in ('palette_pair_value','arm64_palette_boolean_value', 'arm64_palette_boolean_result','arm64_palette_optional_search'):
            validate_palette_pair(row)
        elif row['transform'] == 'palette_group_index':
            # These words describe two palette layouts and the alias policy.
            # The selected bank and every color are ROM inputs, not group words.
            g = groups
            if (any(type(row[k]) is not int for k in ('source_count','count','source_width','native_width')) or
                    row['source_width'] != 1 or row['native_width'] != 4 or row['count'] != 1 or
                    len(g) != 8 or any(type(n) is not int for n in g) or
                    not 1 <= g[0] <= 256 or not 0 <= g[1] < 8 or
                    not 0 < g[2] <= (255 >> g[1]) or not 1 <= g[3] <= 256 or
                    not 1 <= g[4] <= 256 or not 1 <= g[5] <= min(g[3],g[4]) or
                    not 1 <= g[6] <= 256 or g[7] not in (0,1) or
                    row['source_count'] <= g[0] or (row['source_count']-g[0]) % 2 or
                    not (g[6]-1)*g[4]+g[5] <= (row['source_count']-g[0])//2 <= 65536):
                raise ValueError('Invalid palette-group extraction metadata')
        elif row['transform'] == 'arm64_strided_row_fragment':
            validate_strided_row(row)
        elif row['transform'] == 'arm64_banked_word_copy':
            g = groups
            if ((len(g) != 7 and not (len(g) == 8 and g[7] == 1)) or any(type(n) is not int for n in g) or
                    any(type(row[k]) is not int for k in ('source_count','source_width','native_width','count')) or
                    (row['source_count'],row['source_width'],row['native_width']) != (2,2,1) or
                    row['native_representation'] != 'generated_native_block' or
                    not 12 <= row['count'] <= 140 or row['count'] % 4 or
                    not 0 <= g[0] < 65536 or g[0] % 2 or not 0 < g[1] <= 65536-g[0] or
                    not 2 <= g[2] <= 128 or g[2] & (g[2]-1) or g[1] % g[2] or
                    any(not 0 <= n < 31 for n in g[3:6]) or len(set(g[3:6])) != 3 or
                    not 0 <= g[6] <= 4095):
                raise ValueError('Invalid native word-copy ABI metadata')
        else:
            # Only the baseline and selected-cell index can participate here.
            # They are extraction/format coordinates, not the palette/position
            # outputs. Authenticate the entire generated metadata symbol below;
            # never extend this allowance into adjacent arguments or code.
            g = groups
            if (len(g) != 16 or any(type(n) is not int for n in g) or
                    any(type(row[k]) is not int for k in ('source_count','source_width','native_width')) or
                    row['source_width'] != 1 or row['native_width'] != 1 or
                    row['native_representation'] != 'generated_native_block' or
                    type(row['count']) is not int or row['count'] not in range(28,41,4) or
                    not 1 <= g[0] <= 256 or not 1 <= g[2] <= 3 or not 0 <= g[1] <= 8-g[2] or
                    not 0 <= g[3] <= 65535 or not 1 <= g[4] <= 4 or
                    any(not 1 <= n <= 256 for n in g[5:8]) or not 0 <= g[8] < g[7] or
                    not 2*g[0]+4 <= row['source_count'] <= 2*g[0]+514 or row['source_count'] % 2 or
                    not 0 <= g[9] < (row['source_count']-2*g[0]-2)//2 or
                    not 0 <= g[10] <= 4095 or g[10] % 8 or not 0 <= g[11] <= 65535 or
                    not 1 <= g[12] <= 10 or not 0 <= g[13] < 14 or
                    any(not 0 <= n < 2**32 or n % 4 for n in g[14:]) or
                    g[14]+row['count'] > 2**32 or g[14] <= g[15] < g[14]+row['count'] or
                    not -(1 << 27) <= g[15]-(g[14]+row['count']-4) < (1 << 27)):
                raise ValueError('Invalid numbered caller extraction metadata')
        name = row['id'] + '_groups'
        symbol = '__ZN3ff612_GLOBAL__N_1' + str(len(name)) + name + 'E'
        at = symbols.get(symbol)
        expected = struct.pack('<' + 'I' * len(groups), *groups)
        if (type(at) is not int or at < 0 or at % 4 or
                not any(start <= at and at + len(expected) <= end for start, end in sections) or
                data[at:at + len(expected)] != expected):
            raise ValueError('Generated extraction metadata differs from its reviewed recipe')
        if row['transform'] == 'arm64_strided_row_fragment':
            # A combined row selection and paired load can match a short
            # probe in its two input register numbers (b, c). Only those
            # words in the verified symbol qualify. Exclude row geometry,
            # the operation selector, the stack offset and adjacent bytes.
            if groups[4] == 3 and groups[8]:
                intervals.append((at + 6 * 4, at + 8 * 4))
            continue
        # Only the four ABI words qualify for this copy profile. The selected
        # destination and extent are ROM operands, never metadata exceptions.
        # Paired palettes admit only the eight representation words. The
        # projection selector and native ABI/linkage suffix stay excluded.
        intervals.append((at, at + 32) if row['transform'] in (
                             'palette_pair_value','arm64_palette_boolean_value', 'arm64_palette_boolean_result','arm64_palette_optional_search')
                         else (at + 12, at + 28) if row['transform'] == 'arm64_banked_word_copy'
                         else (at + 8, at + len(expected) - 8)
                         if row['transform'] in ('arm64_inline_byte_append', 'arm64_stack_byte_argument')
                         else (at + 32, at + 40) if row['transform'] == 'arm64_number_choice'
                         else (at, at + len(expected)))
    # Distinct verified format arrays can be placed next to one another. A
    # coincidental probe may cross their boundary, but every byte must still
    # belong to authenticated metadata. Never bridge alignment gaps or extend
    # these intervals to hashes, pointers, selected values or instructions.
    covered = []
    for start, end in sorted(intervals):
        if covered and start <= covered[-1][1]:
            covered[-1] = (covered[-1][0], max(end, covered[-1][1]))
        else:
            covered.append((start, end))
    intervals = covered
    unwind = compressed_unwind_function_entries(data, symbols)
    fixups = chained_fixup_segment_metadata(data)
    objc_extents = objc_instance_extent_metadata(data, symbols)
    for match in matches:
        at, length = match['offset'], match['length']
        if (type(at) is int and type(length) is int and length in (4, 8) and at % 4 == 0 and
                any(start <= at and at+length <= end for start,end in objc_extents)):
            continue
        if (type(at) is int and type(length) is int and length == 4 and
                any(start <= at and at+length <= end for start,end in unwind)):
            continue
        if (type(at) is int and type(length) is int and length in (4,8) and
                any(start <= at and at+length <= end for start,end in fixups)):
            continue
        if (type(at) is not int or type(length) is not int or at < 0 or at % 4 or
                length <= 0 or length % 4 or
                not any(start <= at and at + length <= end for start, end in intervals)):
            raise ValueError('Original-material match outside authenticated extraction layout')


def coalesce_material_ranges(ranges, materials, representations=None):
    """Remove an already authenticated contained probe with its owning range.

    Equal or nested data need one restoration. A zero word immediately
    before a constant array can also make its first word match a generated
    input pair. Require the array to own the entire nonzero part of that
    match. The stripped image still has to pass every original probe.
    """
    ordered = sorted(ranges, key=lambda row: (row[0], -len(materials[row[1]])))
    result = []
    for at, identity in ordered:
        value = materials[identity]
        if at < 0 or not value:
            raise ValueError('Invalid material location')
        if result:
            previous, owner = result[-1]
            parent = materials[owner]
            if at < previous + len(parent):
                relative = at - previous
                if (representations is not None and
                        representations[owner] == 'generated_block_input' and
                        representations[identity] == 'constant_array' and
                        at % 4 == 0 and relative == 4 and len(value) > 4 and
                        parent == bytes(4) + value[:4]):
                    # The leading word is already zero. Removing and restoring
                    # the complete array also removes and restores the pair.
                    result[-1] = (at, identity)
                    continue
                if relative + len(value) > len(parent) or parent[relative:relative + len(value)] != value:
                    raise ValueError('Overlapping material locations')
                continue
        result.append((at, identity))
    return result


def template_rebase_matches(data, specs, materials):
    """Classify only exact matches crossing a linker rebase and a zero field.

    Only pairs already stripped through the authenticated scalar plan can
    qualify. The actual scalar consumers still need complete field coverage.
    Aligned data, constant arrays and arbitrary unaligned copies never qualify.
    """
    tails = set()
    chained_fixup_segment_metadata(data, rebase_tails=tails)
    pairs = {}
    for i, spec in enumerate(specs):
        if (spec['native_representation'] == 'reviewed_fields' and
                spec['native_width'] == 4 and spec['count'] == 2):
            pairs.setdefault(materials[i], []).append(i)
    return {(i, pos) for pos in tails for i in pairs.get(data[pos:pos+8], ())}


def template_indirect_matches(data, specs, materials, symbols):
    """Recognize two overlapping probes in four INDIRECT_SYMBOL_LOCAL records.

    Require the corresponding __got slots to be actual chained rebases to
    the four save exception type descriptors. This identifies linker records
    only. All compiled scalar consumers still need the normal field plan.
    """
    signature, _ = layout(data)
    end = 32 + struct.unpack_from('<I', data, 20)[0]
    cursor, owners, tables, indices, slots = 32, [], [], [], []
    while cursor < end:
        cmd, size = struct.unpack_from('<II', data, cursor)
        if cmd == 2 and size == 24:  # LC_SYMTAB
            tables.append(struct.unpack_from('<4I', data, cursor+8))
        if cmd == 0xb and size == 80:  # LC_DYSYMTAB
            indices.append(struct.unpack_from('<II', data, cursor+56))
        if cmd == 0x19:
            name = data[cursor+8:cursor+24].rstrip(b'\0')
            vm, _, file, extent = struct.unpack_from('<4Q', data, cursor+24)
            if name == b'__LINKEDIT':
                owners.append((file, file+extent))
            if name == b'__DATA_CONST':
                for section in range(cursor+72, cursor+size, 80):
                    if data[section:section+16].rstrip(b'\0') != b'__got':
                        continue
                    addr, length, offset = struct.unpack_from('<QQI', data, section+32)
                    flags, first = struct.unpack_from('<II', data, section+64)
                    if (data[section+16:section+32].rstrip(b'\0') != name or
                            flags != 6 or offset % 8 or length % 8 or addr-vm != offset-file or
                            not end <= file <= offset < offset+length <= file+extent <= signature):
                        raise ValueError('Unreviewed non-lazy pointer section')
                    slots.append((offset, length//8, first, file+extent))
        cursor += size
    if not (len(owners) == len(tables) == len(indices) == len(slots) == 1):
        return set()
    begin, stop = owners[0]
    sym, nsyms, strings, strlen = tables[0]
    table, count = indices[0]
    got, entries, first, segment_end = slots[0]
    if (table % 4 or first+entries > count or
            not segment_end <= begin <= sym < sym+16*nsyms == table or
            not table+4*count <= strings < strings+strlen <= signature <= stop <= len(data)):
        raise ValueError('Unreviewed indirect symbol table extent')
    names = ('__ZTIN3ff611SaveChangedE', '__ZTIN3ff613SaveUncertainE',
             '__ZTIN3ff616IncompatibleSaveE', '__ZTIN3ff68SaveBusyE')
    targets = tuple(symbols.get(name) for name in names)
    if None in targets or len(set(targets)) != len(names):
        return set()
    rebases = {}
    chained_fixup_segment_metadata(data, rebases=rebases)
    records = struct.pack('<I', 0x80000000) * len(names)
    matches = set()
    for j in range(entries-len(names)+1):
        at = table + (first+j)*4
        if data[at:at+len(records)] != records:
            continue
        if tuple(rebases.get(got+8*(j+k)) for k in range(len(names))) != targets:
            continue
        for i, spec in enumerate(specs):
            if (spec['id'] == 'world_ship_sprite_origin' and
                    spec['native_representation'] == 'reviewed_fields' and
                    spec['native_width'] == 4 and spec['count'] == 2 and
                    materials[i] == data[at+3:at+11] == data[at+7:at+15]):
                matches.update(((i, at+3), (i, at+7)))
    return matches


def template_unwind_matches(data, specs, materials, symbols):
    """Recognize four-byte probes spanning two real compact-unwind entries.

    The linker emits a compressed table of native function starts. Authenticate
    both adjacent entries against symbols on the same page. Never classify
    aligned words, code, padding, encodings or the actual array this way.
    """
    matches = set()
    pages = compressed_unwind_function_entries(data, symbols)
    for i, spec in enumerate(specs):
        if spec['native_representation'] != 'constant_array' or len(materials[i]) != 4:
            continue
        for start, end in pages:
            cursor = start
            while (at := data.find(materials[i], cursor, end)) >= 0:
                if at % 4:
                    matches.add((i, at))
                cursor = at + 1
    return matches


def strip_image(path, materials, representations=None, specs=None, profiles=None):
    if representations is None:
        representations = ['constant_array'] * len(materials)
    if len(representations) != len(materials) or any(
            value not in ('constant_array', 'reviewed_fields', 'folded_pending',
                          'generated_native_block', 'generated_block_input') for value in representations):
        raise ValueError('Unreviewed native representation plan')
    path = Path(path)
    original = path.read_bytes()
    prefix, sections = layout(original)
    result = bytearray(original)
    ranges = block_plan(path, original, specs, materials, profiles) if profiles else []
    generated = {material for _, material in ranges}
    for material, representation in enumerate(representations):
        if representation == 'generated_native_block' and material not in generated:
            raise ValueError('Missing generated native block removal plan')
        if representation == 'generated_block_input' and (specs is None or profiles is None or
                not any(specs[material]['id'] in block['inputs'] for block in profiles.get('blocks', []))):
            raise ValueError('Missing generated native input consumer')
    # An authenticated owner is not permission to leave a second compiled copy
    # elsewhere. Compare every generated fragment with the original image.
    unwind = None
    for material, representation in enumerate(representations):
        if representation != 'generated_native_block':
            continue
        value, cursor = materials[material], 0
        while (found := original.find(value, cursor)) >= 0:
            if not any(at == found and materials[owner] == value for at, owner in ranges):
                # A four-byte pattern can straddle two compressed function
                # records. Authenticate both against the linked text symbols.
                # Aligned matches, padding, code and constants still fail.
                if len(value) != 4 or found % 4 == 0:
                    raise ValueError('Unreviewed duplicate generated native fragment')
                if unwind is None:
                    unwind = compressed_unwind_function_entries(original, symbol_offsets(path, original))
                if not any(start <= found and found + 4 <= end for start, end in unwind):
                    raise ValueError('Unreviewed duplicate generated native fragment')
            cursor = found + 1
    probes = material_probes(materials, representations, specs)
    signature_hashes = code_signature_hash_intervals(original)
    rebases = template_rebase_matches(original, specs, materials) if profiles and specs else set()
    crossings, indirect = set(), set()
    if profiles and specs:
        symbols = symbol_offsets(path, original)
        crossings = template_unwind_matches(original, specs, materials, symbols)
        indirect = template_indirect_matches(original, specs, materials, symbols)
    for material, value in probes:
        # Count globally, then require each occurrence to be inside reviewed
        # constant sections. An optimizer moving it elsewhere must fail closed.
        positions, cursor = [], 0
        while (found := original.find(value, cursor)) >= 0:
            # Require the array itself even if its probe also crosses records.
            if (material, found) not in crossings:
                positions.append(found)
            cursor = found + 1
        if not positions:
            if representations[material] in ('reviewed_fields', 'folded_pending', 'generated_block_input'):
                # Scalar fields have their own authenticated removal pass below.
                # folded_pending additionally retains unresolved compiler shape
                # or other representations and continues to block publication.
                continue
            raise ValueError('Native material no longer has a reviewed contiguous representation')
        for at in positions:
            if (material, at) in rebases or (material, at) in indirect:
                continue
            if any(start <= at and at + len(value) <= stop for start, stop in signature_hashes):
                continue
            if not any(start <= at and at + len(value) <= stop for start, stop in sections):
                raise ValueError('Native material occurrence is outside reviewed data sections')
            ranges.append((at, material))
    ranges = coalesce_material_ranges(ranges, materials, representations)
    end = 0
    for at, material in ranges:
        if at < end or at + len(materials[material]) > prefix:
            raise ValueError('Overlapping material locations')
        end = at + len(materials[material])
        result[at:end] = bytes(len(materials[material]))
    fields = field_plan(path, original, specs, materials, profiles) if profiles else []
    coverage = material_field_coverage(specs, profiles, path.name) if specs is not None and profiles else {}
    for material, representation in enumerate(representations):
        if representation == 'reviewed_fields' or (representation == 'generated_block_input' and
                                                   specs is not None and specs[material]['count'] == 1):
            covered = coverage.get(specs[material]['id'], set()) if specs is not None else set()
            if specs is None or covered != set(range(specs[material]['count'])):
                raise ValueError('Missing reviewed scalar removal plan')
    for field in fields:
        at, _, _, _, _, _, _, shift, width, _, _ = field
        if at + 4 > prefix or any(at < pos + len(materials[m]) and pos < at + 4 for pos, m in ranges):
            raise ValueError('Native field overlaps data/signature')
        mask = ((1 << width) - 1) << shift
        struct.pack_into('<I', result, at, struct.unpack_from('<I', result, at)[0] & ~mask)
    # Adjacent array and scalar removals can create transient byte matches.
    # Check the complete output: this also catches new matches introduced by
    # scalar clearing, which checking only the intermediate array pass misses.
    for material, value in probes:
        cursor = 0
        while (at := result.find(value, cursor)) >= 0:
            if (material, at) in crossings:
                start = at - at % 4
                if result[start:start+8] != original[start:start+8]:
                    raise ValueError('Compact unwind entries changed during stripping')
                cursor = at+1
                continue
            if (material, at) in indirect and result[at-3:at+9] == original[at-3:at+9]:
                cursor = at+1
                continue
            if (material, at) in rebases and result[at-2:at+14] == original[at-2:at+14]:
                cursor = at+1
                continue
            # The old signature is replaced immediately after stripping. Only
            # digests authenticated against the ORIGINAL image qualify here;
            # an equal occurrence anywhere in the stripped runtime still fails.
            if not any(a <= at and at+len(value) <= b and
                       result[a:b] == original[a:b] for a,b in signature_hashes):
                raise ValueError('Original material survived stripping')
            cursor = at+1
    path.write_bytes(result)
    return prefix, sha(original[:prefix]), ranges, fields


def write_map(path, image_path, recipe, stripped):
    prefix, restored_hash, ranges, fields = stripped
    image = Path(image_path).read_bytes()
    if layout(image)[0] != prefix:
        raise ValueError('Signing changed the native image layout')
    data = (b'FF6RST03' + struct.pack('<II', 3, len(ranges)) + recipe + sha(image) +
            restored_hash + struct.pack('<II', len(image), prefix) +
            struct.pack('<I', len(fields)) + b''.join(struct.pack('<II', *row) for row in ranges) +
            b''.join(struct.pack('<IIIIIiIIIII', *row) for row in fields))
    Path(path).write_bytes(data)
    # The artifact scan authenticates against these exact current-build bytes;
    # no previously reviewed filename/hash can authorize a changed map.
    return data
