# -*- coding: utf-8 -*-
"""从 Project Gutenberg 的 pg_catalog.csv 生成随包书库索引。

输出 src/core/data/catalog.z：zlib 压缩的 TSV，每行 `lang\tid\ttitle\tauthor`。
随包分发 → 搜索离线即时，只有「下载正文」才走网络。
"""
import csv, os, re, struct, zlib

# 仓库根目录：src/scripts/books/ 往上三层
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))))
CSV = os.path.join(ROOT, 'build-windows', 'books', 'pg_catalog.csv')
OUT = os.path.join(ROOT, 'src', 'core', 'data', 'catalog.z')


def tidy_author(s):
    """'Austen, Jane, 1775-1817' -> 'Jane Austen'"""
    s = s.split(';')[0].strip()
    s = re.sub(r',\s*\d{3,4}\s*-\s*\d{0,4}', '', s)      # 生卒年
    parts = [p.strip() for p in s.split(',') if p.strip()]
    if len(parts) >= 2:
        return parts[1] + ' ' + parts[0]
    return parts[0] if parts else ''


def is_fiction(row):
    hay = (row.get('Subjects') or '') + ' ' + (row.get('Bookshelves') or '')
    return 'fiction' in hay.lower() or 'roman' in hay.lower()


def main():
    rows = []
    with open(CSV, encoding='utf-8', newline='') as f:
        for row in csv.DictReader(f):
            if row.get('Type') != 'Text':
                continue
            lang = (row.get('Language') or '').strip()
            if lang.startswith('en'):
                if not is_fiction(row):      # 英语条目太多，只收小说类
                    continue
                code = 'en'
            elif lang.startswith('fr'):
                code = 'fr'
            else:
                continue
            title = re.sub(r'\s+', ' ', row.get('Title') or '').strip()
            if not title:
                continue
            rows.append((code, row['Text#'].strip(), title, tidy_author(row.get('Authors') or '')))

    rows.sort(key=lambda r: (r[0], r[2].lower()))
    lines = ['\t'.join(r) for r in rows]
    blob = '\n'.join(lines).encode('utf-8')
    # qUncompress 要求 qCompress 的那种格式：4 字节大端原始长度 + zlib 流
    packed = struct.pack('>I', len(blob)) + zlib.compress(blob, 9)
    open(OUT, 'wb').write(packed)
    print('entries fr/en = %d / %d' % (sum(1 for r in rows if r[0] == 'fr'),
                                       sum(1 for r in rows if r[0] == 'en')))
    print('raw %d bytes -> %d bytes (%s)' % (len(blob), len(packed), OUT))


if __name__ == '__main__':
    main()
