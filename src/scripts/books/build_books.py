# -*- coding: utf-8 -*-
"""把 Gutenberg 纯文本切成 章节/段落，生成 books_fr.json / books_en.json。

每本书单独配置：正文起点标记 + 章节标题正则（各书排版不同）。
"""
import json, os, re, sys

# 仓库根目录：src/scripts/books/ 往上三层
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))))
SRC = os.path.join(ROOT, 'build-windows', 'books')
OUT_FR = os.path.join(ROOT, 'src', 'core', 'data', 'books_fr.json')
OUT_EN = os.path.join(ROOT, 'src', 'core', 'data', 'books_en.json')

# 说明：sections 里 title 为章节标题，paragraphs 为正文段落（纯文本）。
BOOKS = [
    # ---------------- 法语 ----------------
    dict(lang='fr', gid=None, file=None, pp_sections=True,
         id='book-petit-prince', title='Le Petit Prince', subtitle='小王子',
         author='Antoine de Saint-Exupéry', level='B1',
         source='Gutenberg Australia · 公有领域',
         summary='飞行员在撒哈拉沙漠遇见小王子。语言简单清澈，最适合入门通读一本法语原版书。'),
    dict(lang='fr', gid=800, file='pg800.txt', id='book-tour-du-monde',
         title='Le Tour du monde en quatre-vingts jours', subtitle='八十天环游地球',
         author='Jules Verne', level='B1',
         source='Project Gutenberg #800 · 公有领域',
         summary='福格先生与人打赌八十天环游地球，一路火车轮船，悬念不断。叙事清晰、对话多。',
         start=r'^I$', chapter=r'^[IVXLC]{1,6}$', title_join=2),
    dict(lang='fr', gid=4650, file='pg4650.txt', id='book-candide',
         title='Candide, ou l’optimisme', subtitle='老实人',
         author='Voltaire', level='B2',
         source='Project Gutenberg #4650 · 公有领域',
         summary='伏尔泰的哲理讽刺小说，短小精悍，句法经典，适合体会法语讽刺文风。',
         start=r'^CHAPITRE I\.?$', chapter=r'^CHAPITRE\s+[IVXLC]+\.?$',
         title_join=2, title_join_any=True),
    dict(lang='fr', gid=11770, file='pg11770.txt', id='book-lettres-moulin',
         title='Lettres de mon moulin', subtitle='磨坊书简',
         author='Alphonse Daudet', level='B2',
         source='Project Gutenberg #11770 · 公有领域',
         summary='普罗旺斯的短篇故事集，画面感极强，篇幅短，适合一天读一篇。',
         start=r'^AVANT-PROPOS$', chapter=r'^[A-ZÀ-ÖØ-Þ][A-ZÀ-ÖØ-Þ\'’ \-]{4,60}$',
         title_join=2),
    # ---------------- 英语 ----------------
    dict(lang='en', gid=11, file='pg11.txt', id='book-alice',
         title="Alice's Adventures in Wonderland", subtitle='爱丽丝梦游仙境',
         author='Lewis Carroll', level='B1',
         source='Project Gutenberg #11 · 公有领域',
         summary='掉进兔子洞的爱丽丝的奇幻旅程。对话多、句子短，是英语入门原版书首选。',
         start=r'^CHAPTER I\.?$', chapter=r'^CHAPTER\s+[IVXLC]+\.?$',
         title_join=1, title_join_any=True),
    dict(lang='en', gid=1661, file='pg1661.txt', id='book-sherlock',
         title='The Adventures of Sherlock Holmes', subtitle='福尔摩斯探案集',
         author='Arthur Conan Doyle', level='B2',
         source='Project Gutenberg #1661 · 公有领域',
         summary='十二个独立短篇，每篇一个谜案。情节驱动，读起来停不下来。',
         start=r'^I\.\s+A SCANDAL', chapter=r'^[IVX]+\.\s+[A-Z]'),
    dict(lang='en', gid=1342, file='pg1342.txt', id='book-pride-prejudice',
         title='Pride and Prejudice', subtitle='傲慢与偏见',
         author='Jane Austen', level='B2',
         source='Project Gutenberg #1342 · 公有领域',
         summary='伊丽莎白与达西的经典爱情故事，大量对话与心理描写，长句多，适合进阶。',
         start=r'^It is a truth universally acknowledged', start_is_heading=False,
         first_title='CHAPTER I.', chapter=r'^CHAPTER\s+[IVXLC]+\.?'),
    dict(lang='en', gid=120, file='pg120.txt', id='book-treasure-island',
         title='Treasure Island', subtitle='金银岛',
         author='Robert Louis Stevenson', level='B2',
         source='Project Gutenberg #120 · 公有领域',
         summary='少年吉姆与海盗寻宝的冒险故事。动作场面多，词汇生动。',
         start=r'^PART ONE--',
         chapter=r'^(PART\s+[A-Z\- ]+|CHAPTER\s+[IVXLC]+\.?|[IVXLC]{1,6})$',
         title_join=2, title_join_any=True),
]


def strip_gutenberg(text):
    m = re.search(r'\*\*\*\s*START OF (THE|THIS) PROJECT GUTENBERG.*?\*\*\*', text, re.S | re.I)
    if m:
        text = text[m.end():]
    m = re.search(r'\*\*\*\s*END OF (THE|THIS) PROJECT GUTENBERG', text, re.S | re.I)
    if m:
        text = text[:m.start()]
    # 插图注记可能跨多行（P&P 的版本里就是），非贪婪吃到最近的右括号
    text = re.sub(r'\[Illustration\b.*?\]', '', text, flags=re.S)
    text = re.sub(r'\[eBook\b.*?\]', '', text, flags=re.S)
    text = re.sub(r'\[Illustration\b.*', '', text, flags=re.S)   # 没有闭合括号的残块
    return text


JUNK_RE = re.compile(
    r'^(end of (the )?(project )?gutenberg|produced by |updated editions|chiswick press|'
    r'printed by |the end\.?$|fin\.?$|fin de .+\.$|\*\*\*|\[\d+\])', re.I)


def is_junk(p):
    return bool(JUNK_RE.match(p)) or bool(re.fullmatch(r'[\]\[\(\)\s]+', p))


def clean_para(p):
    p = p.replace('_', '')            # Gutenberg 的斜体标记
    p = re.sub(r'\s+', ' ', p)
    return p.strip()


def split_book(cfg, raw_text):
    text = strip_gutenberg(raw_text).replace('\r\n', '\n').replace('\r', '\n')
    lines = text.split('\n')

    start_re = re.compile(cfg['start'], re.I | re.M) if cfg.get('start') else None
    chapter_re = re.compile(cfg['chapter'])

    sections, cur_title, cur_paras = [], '', []
    started = start_re is None
    buf = []

    def flush_para():
        nonlocal buf
        p = clean_para(' '.join(buf))
        buf = []
        if not p:
            return
        if re.fullmatch(r'\d{1,4}', p):          # 页码
            return
        if re.fullmatch(r'[IVXLC]{1,8}\.?', p):   # 单独一行的罗马数字（标题残留）
            return
        if is_junk(p):
            return
        cur_paras.append(p)

    def is_caps(s):
        letters = [c for c in s if c.isalpha()]
        return bool(letters) and all(c.isupper() for c in letters)

    i = 0
    while i < len(lines):
        stripped = lines[i].strip()
        matched_start = False
        if not started:
            if start_re and start_re.match(stripped):
                started = True
                matched_start = True
            else:
                i += 1
                continue

        if chapter_re.match(stripped) or (matched_start and cfg.get('start_is_heading', True)):
            flush_para()
            title = stripped
            # 章节标题常写在紧随其后的若干行里（"CHAPTER I." / "Down the Rabbit-Hole"）。
            # title_join = 最多粘几行；title_join_any = 允许普通大小写副标题（Alice/Candide）。
            # 规则：全大写副题、或本身也是标题行、或允许 any 时才粘；单独罗马数字行不粘。
            join_left = cfg.get('title_join', 0)
            join_any = cfg.get('title_join_any', False)
            while join_left > 0:
                j = i + 1
                while j < len(lines) and not lines[j].strip():
                    j += 1
                if j >= len(lines):
                    break
                nxt = lines[j].strip()
                if len(nxt) > 90:
                    break
                if re.fullmatch(r'[IVXLC]{1,8}\.?', nxt) and not chapter_re.match(nxt):
                    break
                if not (join_any or is_caps(nxt) or chapter_re.match(nxt)):
                    break
                # 硬换行续写的标题用空格拼（两段都是全大写或下一行小写开头），
                # 副标题用 · 分隔。
                prev = title.split(' · ')[-1]
                # 副标题已经以句号收尾（Candide 的 "Conclusion."）就不再加正文
                if join_left < cfg.get('title_join', 0) and prev.rstrip().endswith(('.', '!', '?')):
                    break
                # 副标题都不长；粘到一行长句说明已经进入正文
                if join_left < cfg.get('title_join', 0) and len(nxt) > 60:
                    break
                if re.fullmatch(r'[IVXLC]{1,8}\.?', prev):
                    sep = ' · '                 # 罗马数字章号之后总是副标题
                elif (is_caps(prev) and is_caps(nxt)) or nxt[:1].islower():
                    sep = ' '                   # 硬换行续写
                else:
                    sep = ' · '
                # 长度兜底：非全大写续写一旦让标题变长，多半已经把正文首行吞进来了
                cap = 180 if sep == ' ' and is_caps(prev) and is_caps(nxt) else 100
                if len(title) + len(sep) + len(nxt) > cap:
                    break
                title = title + sep + nxt
                i = j
                join_left -= 1
            if cur_title or cur_paras:
                # 有的版本（P&P）第一章没有标题行，用 first_title 补
                sections.append({'title': cur_title or (cfg.get('first_title') or ''),
                                 'paragraphs': cur_paras})
            cur_title, cur_paras = title, []
        elif not stripped:
            flush_para()
        else:
            buf.append(stripped)
        i += 1
    flush_para()
    if cur_title or cur_paras:
        sections.append({'title': cur_title, 'paragraphs': cur_paras})
    dead = ('TABLE', 'CONTENTS', 'TABLE OF CONTENTS', 'TABLE DES MATIERES', 'INDEX')
    return [s for s in sections
            if s['paragraphs'] and s['title'].strip().upper().strip('.') not in dead]


def build(cfg):
    if cfg.get('pp_sections'):
        data = json.load(open(os.path.join(ROOT, 'src', 'core', 'data', 'books.json'),
                              encoding='utf-8'))
        secs = data['books'][0]['sections']
        secs = [s for s in secs if s['title'].upper() != 'THE END']
        return secs
    raw = open(os.path.join(SRC, cfg['file']), encoding='utf-8', errors='replace').read()
    return split_book(cfg, raw)


def main():
    by_lang = {'fr': [], 'en': []}
    for cfg in BOOKS:
        secs = build(cfg)
        paras = sum(len(s['paragraphs']) for s in secs)
        words = sum(len(p.split()) for s in secs for p in s['paragraphs'])
        print('%-28s sections=%2d paras=%4d words=%6d' % (cfg['id'], len(secs), paras, words))
        for s in secs[:2]:
            print('    [T] %-46s | %s' % (s['title'][:46], s['paragraphs'][0][:70] if s['paragraphs'] else ''))
        by_lang[cfg['lang']].append({
            'id': cfg['id'], 'title': cfg['title'], 'subtitle': cfg['subtitle'],
            'author': cfg['author'], 'category': '名著', 'level': cfg['level'],
            'source': cfg['source'], 'summary': cfg['summary'], 'sections': secs,
        })

    for lang, path in (('fr', OUT_FR), ('en', OUT_EN)):
        doc = {
            'comment': '内置公版名著库（%s）。正文来自 Project Gutenberg（公有领域），'
                       '按章节切分；C++ 侧拍平成 reading 条目，章节标题作为 h=true 的段落。' % lang,
            'books': by_lang[lang],
        }
        json.dump(doc, open(path, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
        print(lang, '->', path, os.path.getsize(path), 'bytes')


if __name__ == '__main__':
    main()
