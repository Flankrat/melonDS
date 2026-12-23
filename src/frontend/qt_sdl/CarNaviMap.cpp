/*
    Copyright 2016-2026 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>

#include "CarNaviMap.h"

// ---- names

static const QHash<QString, QString>& Syllables()
{
    static const QHash<QString, QString> table = []()
    {
        QHash<QString, QString> t;
        const QStringList list = QString::fromUtf8(
            "あ a い i う u え e お o か ka き ki く ku け ke こ ko さ sa し shi す su せ se そ so "
            "た ta ち chi つ tsu て te と to な na に ni ぬ nu ね ne の no は ha ひ hi ふ fu へ he ほ ho "
            "ま ma み mi む mu め me も mo や ya ゆ yu よ yo ら ra り ri る ru れ re ろ ro わ wa ゐ i ゑ e を o ん n "
            "が ga ぎ gi ぐ gu げ ge ご go ざ za じ ji ず zu ぜ ze ぞ zo だ da ぢ ji づ zu で de ど do "
            "ば ba び bi ぶ bu べ be ぼ bo ぱ pa ぴ pi ぷ pu ぺ pe ぽ po ゔ vu "
            "ふぁ fa ふぃ fi ふぇ fe ふぉ fo てぃ ti でぃ di とぅ tu どぅ du うぃ wi うぇ we うぉ wo しぇ she ちぇ che じぇ je "
            "ゔぁ va ゔぃ vi ゔぇ ve ゔぉ vo つぁ tsa てゅ tyu でゅ dyu ぁ a ぃ i ぅ u ぇ e ぉ o ゃ ya ゅ yu ょ yo ゎ wa ゖ ke ゕ ka").split(' ');
        for (int i = 0; i + 1 < list.size(); i += 2) t[list[i]] = list[i + 1];
        for (const char* row : { "き ky", "ぎ gy", "し sh", "じ j", "ち ch", "ぢ j", "に ny", "ひ hy", "び by", "ぴ py", "み my", "り ry" })
        {
            const QStringList r = QString::fromUtf8(row).split(' ');
            const char* small[3][2] = { { "ゃ", "a" }, { "ゅ", "u" }, { "ょ", "o" } };
            for (auto& s : small) t[r[0] + QString::fromUtf8(s[0])] = r[1] + s[1];
        }
        return t;
    }();
    return table;
}

/// One kind of kana and plain digits, whatever they came as.
static QString Plain(const QString& text)
{
    QString out;
    for (QChar c : text)
    {
        const ushort u = c.unicode();
        if (u >= 0x30A1 && u <= 0x30F6) out += QChar(u - 0x60);
        else if (u >= 0xFF01 && u <= 0xFF5E) out += QChar(u - 0xFEE0);
        else if (u == 0x3000) out += ' ';
        else out += c;
    }
    return out;
}

/// Whether the u at this place starts a word of its own, as in Maruno-uchi, rather than
/// making the o before it longer.
static bool OwnU(const QString& kana, int at, const QString& name)
{
    if (at + 1 >= kana.size() || name.isEmpty()) return false;
    static const std::map<QString, QString> words =
    {
        { "ち", "内打撃" }, { "え", "上植" }, { "ら", "浦裏" }, { "み", "海" }, { "し", "牛丑潮氏" }, { "ま", "馬午" }, { "め", "梅埋" },
        { "ん", "運雲" }, { "お", "魚" }, { "た", "歌唄" }, { "さ", "兎" }, { "す", "臼薄" }, { "わ", "上" }, { "ば", "姥" }, { "ず", "渦" },
    };
    const auto word = words.find(kana.mid(at + 1, 1));
    if (word == words.end()) return false;
    if (kana.mid(at - 1, 1) == QString::fromUtf8("こ") && name.contains(QChar(0x6CB3))) return false;     // Kochi
    for (QChar c : word->second)
        if (name.contains(c)) return true;
    return false;
}

QString NaviMap::Romanize(const QString& kana, const QString& name)
{
    const QString k = Plain(kana);
    const auto& table = Syllables();
    QString out;
    bool twice = false;
    for (int i = 0; i < k.size();)
    {
        const QChar c = k[i];
        if (c == QChar(0x3063)) { twice = true; i++; continue; }        // small tsu
        if (c == QChar(0x30FC)) { i++; continue; }                      // the long mark
        if (c == QChar(0x30FB)) { out += ' '; i++; continue; }
        int used = 2;
        QString s = i + 1 < k.size() ? table.value(k.mid(i, 2)) : QString();
        if (s.isEmpty()) { used = 1; s = table.value(k.mid(i, 1)); }
        if (s.isEmpty())
        {
            if (c.unicode() < 0x80) out += c;                           // digits and letters stay, the rest goes
            twice = false;
            i++;
            continue;
        }
        if (twice && !QString("aiueon").contains(s[0])) s.prepend(s.startsWith("ch") ? QChar('t') : s[0]);
        twice = false;

        const QChar before = out.isEmpty() ? QChar() : out.back();
        const bool longer = (s == "u" && ((before == 'o' && !OwnU(k, i, name)) || before == 'u')) || (s == "o" && before == 'o' && k.mid(i - 1, 1) != QString::fromUtf8("う"));
        if (!longer) out += s;
        i += used;
    }

    bool start = true;
    for (QChar& c : out)
    {
        if (start && c.isLetter()) { c = c.toUpper(); start = false; }
        if (c == ' ') start = true;
    }
    return out.trimmed();
}

struct Word { const char *Name, *Reading, *English; };

// a % is where the rest of the name goes. Longer ones first, where one ends in another
static const Word Endings[] =
{
    { "一丁目", "いっちょうめ", "% 1-chome" }, { "二丁目", "にちょうめ", "% 2-chome" }, { "三丁目", "さんちょうめ", "% 3-chome" },
    { "四丁目", "よんちょうめ", "% 4-chome" }, { "五丁目", "ごちょうめ", "% 5-chome" }, { "六丁目", "ろくちょうめ", "% 6-chome" },
    { "七丁目", "ななちょうめ", "% 7-chome" }, { "八丁目", "はっちょうめ", "% 8-chome" }, { "九丁目", "きゅうちょうめ", "% 9-chome" },
    { "駅", "えき", "% Sta." }, { "旅客ターミナル", "りょきゃくたーみなる", "% Ferry Terminal" }, { "貨物ターミナル", "かもつたーみなる", "% Freight Terminal" }, { "ターミナル", "たーみなる", "% Terminal" },
    { "モノレール", "ものれーる", "% Monorail" }, { "スカイライン", "すかいらいん", "% Skyline" }, { "ドライブウェイ", "どらいぶうぇい", "% Driveway" }, { "ライン", "らいん", "% Line" }, { "ターンパイク", "たーんぱいく", "% Turnpike" }, { "ヒルズ", "ひるず", "% Hills" },
    { "鉄道", "てつどう", "% Railway" }, { "登山道", "とざんどう", "% Trail" }, { "遊歩道", "ゆうほどう", "% Trail" }, { "運河", "うんが", "% Canal" }, { "用水", "ようすい", "% Canal" }, { "遺跡", "いせき", "% Ruins" }, { "教会", "きょうかい", "% Church" }, { "記念館", "きねんかん", "% Memorial Hall" },
    { "球場", "きゅうじょう", "% Ballpark" }, { "運動場", "うんどうじょう", "% Sports Ground" }, { "特別支援学校", "とくべつしえんがっこう", "% Special School" }, { "新幹線", "しんかんせん", "% Shinkansen" }, { "本線", "ほんせん", "% Main Line" }, { "線", "せん", "% Line" },
    { "空港", "くうこう", "% Airport" }, { "漁港", "ぎょこう", "% Fishing Port" }, { "港", "こう", "Port of %" }, { "湾", "わん", "% Bay" },
    { "海岸", "かいがん", "% Coast" }, { "半島", "はんとう", "% Peninsula" }, { "湖", "こ", "Lake %" }, { "貯水池", "ちょすいち", "% Reservoir" },
    { "池", "いけ", "% Pond" }, { "川", "がわ", "% River" }, { "川", "かわ", "% River" }, { "滝", "たき", "% Falls" }, { "滝", "だき", "% Falls" }, { "ダム", "だむ", "% Dam" },
    { "山", "さん", "Mt. %" }, { "山", "ざん", "Mt. %" }, { "山", "やま", "Mt. %yama" }, { "岳", "だけ", "Mt. %dake" }, { "岳", "たけ", "Mt. %take" }, { "峠", "とうげ", "% Pass" },
    { "岬", "みさき", "Cape %" }, { "大橋", "おおはし", "% Bridge" }, { "トンネル", "とんねる", "% Tunnel" }, { "有料道路", "ゆうりょうどうろ", "% Toll Road" },
    { "自動車道", "じどうしゃどう", "% Expwy" }, { "高速道路", "こうそくどうろ", "% Expwy" }, { "道路", "どうろ", "% Road" }, { "街道", "かいどう", "% Kaido" }, { "通り", "とおり", "%-dori" }, { "通り", "どおり", "%-dori" }, { "通", "どおり", "%-dori" }, { "通", "とおり", "%-dori" },
    { "植物園", "しょくぶつえん", "% Botanical Garden" }, { "動物園", "どうぶつえん", "% Zoo" }, { "遊園地", "ゆうえんち", "% Amusement Park" }, { "庭園", "ていえん", "% Garden" }, { "公園", "こうえん", "% Park" },
    { "神社", "じんじゃ", "% Shrine" }, { "神宮", "じんぐう", "% Shrine" }, { "大社", "たいしゃ", "% Grand Shrine" }, { "稲荷", "いなり", "% Inari Shrine" }, { "八幡宮", "はちまんぐう", "% Hachimangu Shrine" }, { "天満宮", "てんまんぐう", "% Tenmangu Shrine" },
    { "東照宮", "とうしょうぐう", "% Toshogu Shrine" }, { "寺", "じ", "%ji Temple" }, { "寺", "てら", "%tera Temple" }, { "寺", "でら", "%dera Temple" }, { "城跡", "じょうあと", "% Castle Ruins" }, { "城跡", "じょうせき", "% Castle Ruins" }, { "城", "じょう", "% Castle" }, { "古墳", "こふん", "% Tomb" }, { "跡", "あと", "% Site" },
    { "女子大学", "じょしだいがく", "% Women's Univ." }, { "女子大", "じょしだい", "% Women's Univ." }, { "工業大", "こうぎょうだい", "% Inst. of Technology" }, { "医科大", "いかだい", "% Medical Univ." }, { "芸術大", "げいじゅつだい", "% Univ. of Arts" }, { "大学", "だいがく", "% Univ." }, { "大", "だいがく", "% Univ." }, { "大", "だい", "% Univ." }, { "高専", "こうせん", "% Tech. College" }, { "高校", "こうこう", "% High School" }, { "高", "こう", "% High School" },
    { "中学校", "ちゅうがっこう", "% Jr. High School" }, { "小学校", "しょうがっこう", "% School" }, { "病院", "びょういん", "% Hospital" }, { "市役所", "しやくしょ", "% City Hall" }, { "区役所", "くやくしょ", "% Ward Office" }, { "町役場", "まちやくば", "% Town Hall" }, { "村役場", "むらやくば", "% Village Hall" },
    { "県庁", "けんちょう", "% Prefectural Office" }, { "府庁", "ふちょう", "% Prefectural Office" }, { "都庁", "とちょう", "% Metropolitan Office" }, { "道庁", "どうちょう", "% Prefectural Office" }, { "振興局", "しんこうきょく", "% Subprefectural Office" },
    { "美術館", "びじゅつかん", "% Art Museum" }, { "博物館", "はくぶつかん", "% Museum" }, { "資料館", "しりょうかん", "% Museum" }, { "図書館", "としょかん", "% Library" }, { "体育館", "たいいくかん", "% Gym" }, { "文化会館", "ぶんかかいかん", "% Culture Hall" }, { "会館", "かいかん", "% Hall" }, { "市民会館", "しみんかいかん", "% Civic Hall" },
    { "野球場", "やきゅうじょう", "% Ballpark" }, { "競技場", "きょうぎじょう", "% Stadium" }, { "競馬場", "けいばじょう", "% Racecourse" }, { "ゴルフ場", "ごるふじょう", "% Golf Course" }, { "スキー場", "すきーじょう", "% Ski Area" }, { "キャンプ場", "きゃんぷじょう", "% Campsite" }, { "温泉", "おんせん", "% Onsen" }, { "市場", "しじょう", "% Market" }, { "市場", "いちば", "% Market" },
    { "工場", "こうじょう", "% Factory" }, { "発電所", "はつでんしょ", "% Power Station" }, { "変電所", "へんでんしょ", "% Substation" }, { "浄水場", "じょうすいじょう", "% Waterworks" }, { "下水処理場", "げすいしょりじょう", "% Sewage Works" }, { "清掃工場", "せいそうこうじょう", "% Waste Plant" }, { "霊園", "れいえん", "% Cemetery" }, { "墓地", "ぼち", "% Cemetery" }, { "気象庁", "きしょうちょう", "Meteorological Agency" }, { "気象台", "きしょうだい", "% Observatory" }, { "灯台", "とうだい", "% Lighthouse" }, { "時計台", "とけいだい", "% Clock Tower" }, { "工業団地", "こうぎょうだんち", "% Industrial Park" }, { "団地", "だんち", "% Danchi" }, { "ふ頭", "ふとう", "% Pier" }, { "埠頭", "ふとう", "% Pier" },
    { "総合センター", "そうごうせんたー", "% General Center" }, { "センター", "せんたー", "% Center" }, { "市民ホール", "しみんほーる", "% Civic Hall" }, { "ホール", "ほーる", "% Hall" }, { "タワー", "たわー", "% Tower" }, { "ホテル", "ほてる", "% Hotel" }, { "ビル", "びる", "% Bldg." }, { "スタジアム", "すたじあむ", "% Stadium" }, { "ドーム", "どーむ", "% Dome" }, { "アリーナ", "ありーな", "% Arena" }, { "プール", "ぷーる", "% Pool" }, { "ゴルフクラブ", "ごるふくらぶ", "% Golf Club" }, { "カントリークラブ", "かんとりーくらぶ", "% Country Club" }, { "ＪＣＴ", "ＪＣＴ", "% JCT" }, { "ＩＣ", "ＩＣ", "% IC" }, { "ＳＡ", "ＳＡ", "% SA" }, { "ＰＡ", "ＰＡ", "% PA" },
};
static const Word Cities[] = { { "市", "し", "% City" }, { "区", "く", "% Ward" } };
static const Word Divisions[] =         // only for the names of cities and so on
{
    { "都", "と", "%" }, { "府", "ふ", "% Pref." }, { "県", "けん", "% Pref." }, { "町", "ちょう", "% Town" }, { "町", "まち", "% Town" }, { "村", "むら", "% Village" }, { "村", "そん", "% Village" }, { "郡", "ぐん", "% District" },
};
static const Word Beginnings[] =
{
    { "東京メトロ", "とうきょうめとろ", "Tokyo Metro %" }, { "地下鉄", "ちかてつ", "Subway %" }, { "近鉄", "きんてつ", "Kintetsu %" }, { "名鉄", "めいてつ", "Meitetsu %" }, { "西鉄", "にしてつ", "Nishitetsu %" }, { "阪急", "はんきゅう", "Hankyu %" }, { "阪神", "はんしん", "Hanshin %" }, { "京阪", "けいはん", "Keihan %" }, { "京急", "けいきゅう", "Keikyu %" }, { "京王", "けいおう", "Keio %" }, { "京成", "けいせい", "Keisei %" }, { "東武", "とうぶ", "Tobu %" }, { "西武", "せいぶ", "Seibu %" }, { "東急", "とうきゅう", "Tokyu %" }, { "小田急", "おだきゅう", "Odakyu %" }, { "都営", "とえい", "Toei %" }, { "国営", "こくえい", "National %" }, { "国立", "こくりつ", "National %" }, { "県立", "けんりつ", "Prefectural %" }, { "市立", "しりつ", "Municipal %" }, { "旧", "きゅう", "Former %" }, { "首都高速", "しゅとこうそく", "Shuto Expwy %" },
};

/// Translate one of these words at the end or beginning of a name. Without a name to go by, or
/// with part of it, the reading alone has to do.
template<size_t N> static bool Peel(const Word (&words)[N], bool end, QString& name, QString& reading, QString& frame, bool inner = false)
{
    const bool blind = name.isEmpty();
    for (const Word& w : words)
    {
        const QString n = QString::fromUtf8(w.Name), r = QString::fromUtf8(w.Reading);
        if (inner && w.English[0] != '%') continue;
        if (end ? !reading.endsWith(r) : !reading.startsWith(r)) continue;
        if (blind)
        {
            if (reading.size() < r.size() + 2 || (r.size() < 4 && n != QString::fromUtf8("線"))) continue;
        }
        else
        {
            if (end ? !name.endsWith(n) : !name.startsWith(n)) continue;
            // what is left of the one has to go with what is left of the other
            if ((name.size() == n.size()) != (reading.size() == r.size())) continue;
        }
        if (end) { name.chop(n.size()); reading.chop(r.size()); }
        else { name.remove(0, n.size()); reading.remove(0, r.size()); }
        frame.replace("%", QString::fromUtf8(w.English));
        return true;
    }
    return false;
}

/// Leave out what stands in brackets, except the number of a block.
static QString Unbracketed(const QString& text)
{
    QString out;
    int depth = 0;
    for (QChar c : text)
    {
        if (c == '(' || c == QChar(0xFF08)) depth++;
        else if (c == ')' || c == QChar(0xFF09)) depth = std::max(0, depth - 1);
        else if (!depth) out += c;
    }
    return out;
}

static QString TranslateName(QString name, QString reading, MapLabel::Kind what)
{
    name = Unbracketed(name);
    reading = Unbracketed(reading);
    if (reading.isEmpty()) return {};
    // along roads and railways every character may stand by itself, each with the reading of all
    if (what == MapLabel::Transport && reading.size() > name.size() * 4) name.clear();
    QString frame = "%";

    // blocks of a town: Kudanminami, 2 chome
    const int chome = reading.indexOf(QString::fromUtf8("ちょうめ"));
    const QString plain = Plain(reading);
    if (chome > 0 && plain[chome - 1].isDigit())
    {
        int from = chome;
        while (from > 0 && plain[from - 1].isDigit()) from--;
        frame = "% " + plain.mid(from, chome - from);
        reading.truncate(from);
        if (reading.isEmpty()) return plain.mid(from, chome - from) + "-chome";
    }
    else
    {
        if (what == MapLabel::City || what == MapLabel::Town)
        {
            if (!Peel(Cities, true, name, reading, frame) && what == MapLabel::City) Peel(Divisions, true, name, reading, frame);
        }
        else if (Peel(Endings, true, name, reading, frame))
        {
            // Horikawa-dori is not Hori River Street, but the site of a temple may be called that
            if (frame.endsWith(" Site") || (frame.endsWith(" Sta.") && name.endsWith(QString::fromUtf8("丁目"))))
                Peel(Endings, true, name, reading, frame, true);
        }
        Peel(Beginnings, false, name, reading, frame);
    }
    return frame.replace("%", NaviMap::Romanize(reading, name)).simplified();
}

QString NaviMap::Translate(const QString& name, const QString& reading) { return TranslateName(name, reading, MapLabel::Place); }

// ---- the vector tiles: "Mapbox vector tile" 2.1, in protocol buffers

namespace
{
struct Reader
{
    const uchar *At, *End;
    bool Bad = false;

    Reader(const uchar* at, const uchar* end) : At(at), End(end) {}
    explicit Reader(const QByteArray& d) : Reader((const uchar*)d.constData(), (const uchar*)d.constData() + d.size()) {}
    [[nodiscard]] bool More() const { return At < End && !Bad; }

    quint64 Number()
    {
        quint64 v = 0;
        for (int shift = 0; shift < 64; shift += 7)
        {
            if (At >= End) break;
            const uchar b = *At++;
            v |= (quint64)(b & 0x7F) << shift;
            if (!(b & 0x80)) return v;
        }
        Bad = true;
        return 0;
    }
    Reader Block()
    {
        const quint64 size = Number();
        if (Bad || size > (quint64)(End - At)) { Bad = true; return { End, End }; }
        const uchar* from = At;
        At += size;
        return { from, At };
    }
    void Skip(int type)
    {
        if (type == 0) Number();
        else if (type == 2) Block();
        else if (type == 1 || type == 5)
        {
            const int size = type == 1 ? 8 : 4;
            if (End - At < size) Bad = true; else At += size;
        }
        else Bad = true;
    }
    [[nodiscard]] QString Text() const { return QString::fromUtf8((const char*)At, (int)(End - At)); }
};

struct Value { qint64 Number = 0; QString Text; };

struct Feature
{
    int Type = 0;                       // 1 points, 2 lines, 3 areas
    std::vector<quint32> Tags, Shape;
};

struct Layer
{
    QString Name;
    double Extent = 4096;
    std::vector<QString> Keys;
    std::vector<Value> Values;
    std::vector<Feature> Features;

    [[nodiscard]] const Value* Get(const Feature& f, const char* key) const
    {
        for (size_t i = 0; i + 1 < f.Tags.size(); i += 2)
            if (f.Tags[i] < Keys.size() && f.Tags[i + 1] < Values.size() && Keys[f.Tags[i]] == QLatin1String(key))
                return &Values[f.Tags[i + 1]];
        return nullptr;
    }
    [[nodiscard]] qint64 Number(const Feature& f, const char* key, qint64 otherwise = -1) const
    {
        const Value* v = Get(f, key);
        return v && v->Text.isEmpty() ? v->Number : otherwise;
    }
};
}

static Value ReadValue(Reader r)
{
    Value v;
    while (r.More())
    {
        const quint64 tag = r.Number();
        switch (tag >> 3)
        {
        case 1: v.Text = r.Block().Text(); break;
        case 4: case 5: case 7: v.Number = (qint64)r.Number(); break;
        case 6: { const quint64 n = r.Number(); v.Number = (qint64)(n >> 1) ^ -(qint64)(n & 1); break; }
        case 3:
            if (r.End - r.At >= 8) { double d; memcpy(&d, r.At, 8); v.Number = std::isfinite(d) && std::abs(d) < 1e15 ? (qint64)d : 0; }
            r.Skip(tag & 7);
            break;
        default: r.Skip(tag & 7);
        }
    }
    return v;
}

static bool ReadTile(const QByteArray& data, std::vector<Layer>& layers)
{
    Reader r(data);
    while (r.More())
    {
        const quint64 tag = r.Number();
        if (tag != (3 << 3 | 2)) { r.Skip(tag & 7); continue; }
        Reader l = r.Block();
        Layer layer;
        while (l.More())
        {
            const quint64 field = l.Number();
            if (field == (1 << 3 | 2)) layer.Name = l.Block().Text();
            else if (field == (3 << 3 | 2)) layer.Keys.push_back(l.Block().Text());
            else if (field == (4 << 3 | 2)) layer.Values.push_back(ReadValue(l.Block()));
            else if (field == (5 << 3 | 0)) layer.Extent = std::max<double>(1, (double)l.Number());
            else if (field == (2 << 3 | 2))
            {
                Reader f = l.Block();
                Feature feature;
                while (f.More())
                {
                    const quint64 part = f.Number();
                    if (part == (3 << 3 | 0)) feature.Type = (int)f.Number();
                    else if (part == (2 << 3 | 2)) { Reader t = f.Block(); while (t.More()) feature.Tags.push_back((quint32)t.Number()); }
                    else if (part == (4 << 3 | 2)) { Reader t = f.Block(); while (t.More()) feature.Shape.push_back((quint32)t.Number()); }
                    else f.Skip(part & 7);
                }
                layer.Features.push_back(std::move(feature));
            }
            else l.Skip(field & 7);
        }
        if (l.Bad) return false;
        layers.push_back(std::move(layer));
    }
    return !r.Bad && !layers.empty();
}

/// A shape, in units of the tile.
static QPainterPath Path(const Feature& f, QPointF* first = nullptr)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    qint64 x = 0, y = 0;
    bool any = false;
    for (size_t i = 0; i < f.Shape.size();)
    {
        const int command = f.Shape[i] & 7;
        size_t count = f.Shape[i++] >> 3;
        if (command == 7) { path.closeSubpath(); continue; }
        if (command != 1 && command != 2) break;
        for (; count && i + 1 < f.Shape.size(); count--, i += 2)
        {
            x += (qint32)(f.Shape[i] >> 1) ^ -(qint32)(f.Shape[i] & 1);
            y += (qint32)(f.Shape[i + 1] >> 1) ^ -(qint32)(f.Shape[i + 1] & 1);
            if (!any && first) *first = QPointF(x, y);
            any = true;
            if (command == 1) path.moveTo(x, y); else path.lineTo(x, y);
        }
    }
    return path;
}

// ---- drawing

/// What the small signs on the map mean; many of them are Japanese characters or say nothing abroad.
static const char* SymbolName(qint64 code)
{
    switch (code)
    {
    case 3201: return "Office";
    case 3202: return "Court";
    case 3203: return "Tax Office";
    case 3204: return "Embassy";
    case 3205: return "City Hall";
    case 3206: return "Town Hall";
    case 3211: return "Police Box";
    case 3212: return "High School";
    case 3213: return "Jr. High";
    case 3214: return "School";
    case 3215: return "Care Home";
    case 3216: return "Museum";
    case 3217: return "Library";
    case 3218: return "Post";
    case 3231: return "Shrine";
    case 3232: return "Temple";
    case 3241: return "Police";
    case 3242: return "Fire Sta.";
    case 3243: return "Hospital";
    case 3244: return "Health Ctr.";
    default: return nullptr;
    }
}

bool NaviMap::Draw(const QByteArray& data, int zoom, int stretch, QPoint part, QImage& picture, std::vector<MapLabel>& labels)
{
    std::vector<Layer> layers;
    if (!ReadTile(data, layers)) return false;

    picture = QImage(256, 256, QImage::Format_RGB32);
    picture.fill(Qt::white);
    QPainter p(&picture);
    p.setRenderHint(QPainter::Antialiasing);

    const double wide = std::pow(2.0, zoom - 16) * stretch;             // against the scale the widths below are made for
    auto each = [&](const char* name, auto&& what)
    {
        for (const Layer& l : layers)
        {
            if (l.Name != QLatin1String(name)) continue;
            const double scale = 256.0 * stretch / l.Extent;
            QTransform to;
            to.translate(-256.0 * part.x(), -256.0 * part.y());
            to.scale(scale, scale);
            for (const Feature& f : l.Features) what(l, f, to);
        }
    };
    auto area = [&](const char* name, QColor colour)
    {
        p.setPen(Qt::NoPen);
        p.setBrush(colour);
        each(name, [&](const Layer&, const Feature& f, const QTransform& to) { if (f.Type == 3) p.drawPath(to.map(Path(f))); });
        p.setBrush(Qt::NoBrush);
    };
    auto pen = [](QColor colour, double width, Qt::PenCapStyle cap = Qt::RoundCap) { return QPen(colour, width, Qt::SolidLine, cap, Qt::RoundJoin); };
    auto dashed = [&](QColor colour, double width, double on, double off)
    {
        QPen q = pen(colour, width, Qt::FlatCap);
        q.setDashPattern({ on / width, off / width });
        return q;
    };

    const QColor water(190, 215, 255), waterline(90, 140, 230);
    area("waterarea", water);
    if (zoom >= 14) area("building", QColor(212, 212, 212));
    area("structurea", QColor(225, 225, 225));

    each("contour", [&](const Layer&, const Feature& f, const QTransform& to)
    {
        if (zoom < 14 || f.Type != 2) return;
        p.setPen(pen(QColor(235, 215, 175), 1));
        p.drawPath(to.map(Path(f)));
    });
    each("river", [&](const Layer&, const Feature& f, const QTransform& to)
    {
        if (f.Type != 2) return;
        p.setPen(pen(waterline, 1));
        p.drawPath(to.map(Path(f)));
    });
    each("coastline", [&](const Layer&, const Feature& f, const QTransform& to)
    {
        if (f.Type != 2) return;
        p.setPen(pen(waterline, 1));
        p.drawPath(to.map(Path(f)));
    });
    each("boundary", [&](const Layer& l, const Feature& f, const QTransform& to)
    {
        const qint64 code = l.Number(f, "ftCode");
        if (f.Type != 2 || code < 1200 || code > 1299) return;
        p.setPen(dashed(QColor(170, 140, 190), 1.2, 6, 3));
        p.drawPath(to.map(Path(f)));
    });

    // roads: the edges of all, then the inside, the important ones over the rest
    struct Road { QPainterPath Line; double Width; int Rank; bool Tunnel, Path; };
    std::vector<Road> roads;
    each("road", [&](const Layer& l, const Feature& f, const QTransform& to)
    {
        const qint64 code = l.Number(f, "ftCode");
        if (f.Type != 2 || code < 2700 || code > 2799) return;          // the others are kerbs and the like
        const qint64 kind = l.Number(f, "rdCtg", 2), width = l.Number(f, "rnkWidth", 1);
        const bool path = code >= 2720;
        static const double widths[] = { 2, 3, 5, 9, 13 };
        double w = path ? 1 : widths[std::clamp<qint64>(width, 0, 4)] * wide;
        int rank = kind == 3 || l.Number(f, "motorway") == 1 ? 3 : kind == 0 ? 2 : kind == 1 ? 1 : 0;
        if (zoom < 14 && !rank && width < 2) return;
        if (zoom < 13 && !rank) return;
        w = std::max(w, rank ? 2.6 : path ? 1.0 : 1.2);
        roads.push_back({ to.map(Path(f)), w, rank, code % 10 == 4, path });
    });
    std::stable_sort(roads.begin(), roads.end(), [](const Road& a, const Road& b) { return a.Rank < b.Rank; });
    static const QColor inside[] = { Qt::white, QColor(255, 232, 150), QColor(255, 200, 110), QColor(100, 200, 145) };
    static const QColor edge[] = { QColor(140, 140, 140), QColor(150, 130, 80), QColor(170, 120, 40), QColor(40, 130, 80) };
    for (const Road& r : roads)
    {
        if (r.Path) p.setPen(dashed(QColor(150, 150, 150), 1, 4, 2));
        else if (r.Tunnel) p.setPen(dashed(edge[r.Rank], r.Width + 2, 4, 3));
        else p.setPen(pen(edge[r.Rank], r.Width + (r.Width < 2 ? 0.4 : 1.8), Qt::FlatCap));
        p.drawPath(r.Line);
    }
    for (int rank = 0; rank < 4; rank++)
        for (const Road& r : roads)
        {
            if (r.Rank != rank || r.Path || (r.Width < 2 && !rank)) continue;
            QColor c = inside[rank];
            if (r.Tunnel) c = c.lighter(rank ? 118 : 100);
            p.setPen(pen(c, r.Width));
            p.drawPath(r.Line);
        }

    each("railway", [&](const Layer& l, const Feature& f, const QTransform& to)
    {
        if (f.Type != 2) return;
        const qint64 code = l.Number(f, "ftCode");
        const QPainterPath line = to.map(Path(f));
        if (code != 8201)
        {
            if (zoom < 16 || code == 2804) return;                      // single tracks
            p.setPen(pen(QColor(170, 170, 170), 1));
            p.drawPath(line);
            return;
        }
        const qint64 state = l.Number(f, "railState", 0);
        const bool station = l.Number(f, "snglDbl") == 4;
        if (state >= 2)
        {
            p.setPen(dashed(station ? QColor(40, 150, 90) : QColor(200, 160, 70), station ? 4 : 2, 8, 4));
            p.drawPath(line);
            return;
        }
        p.setPen(pen(station ? QColor(40, 150, 90) : QColor(80, 80, 80), station ? 6 : 3.4, Qt::FlatCap));
        p.drawPath(line);
        if (station) return;
        p.setPen(dashed(Qt::white, 1.8, 7, 7));
        p.drawPath(line);
    });

    each("label", [&](const Layer& l, const Feature& f, const QTransform& to)
    {
        const Value *name = l.Get(f, "knj"), *reading = l.Get(f, "kana");
        if (!name || !reading) return;                                  // no way to tell how it is said
        const qint64 what = l.Number(f, "annoCtg");
        QPointF at;
        Path(f, &at);
        MapLabel label;
        label.At = to.map(at);
        label.What = what == 422 ? MapLabel::Station : what < 200 ? MapLabel::City : what < 300 ? MapLabel::Town :
                     what >= 320 && what < 330 ? MapLabel::Water : what < 400 ? MapLabel::Nature :
                     what < 500 ? MapLabel::Transport : MapLabel::Place;
        label.Text = TranslateName(name->Text, reading->Text, label.What);
        if (!label.Text.isEmpty()) labels.push_back(label);
    });
    each("symbol", [&](const Layer& l, const Feature& f, const QTransform& to)
    {
        const char* name = zoom >= 15 ? SymbolName(l.Number(f, "ftCode")) : nullptr;
        if (!name || f.Type != 1) return;
        QPointF at;
        Path(f, &at);
        labels.push_back({ MapLabel::Symbol, name, to.map(at) });
    });
    return true;
}

void NaviMap::DrawLabels(QPainter& p, std::vector<MapLabel> labels)
{
    std::stable_sort(labels.begin(), labels.end(), [](const MapLabel& a, const MapLabel& b) { return a.What < b.What; });

    struct Style { QColor Colour; int Size; bool Bold; };
    static const Style styles[] =
    {
        { QColor(0, 110, 60), 13, true }, { QColor(60, 60, 60), 15, true }, { Qt::black, 13, false }, { QColor(30, 80, 200), 12, false },
        { QColor(110, 80, 20), 12, false }, { QColor(0, 110, 60), 11, false }, { QColor(60, 30, 60), 12, false }, { QColor(150, 70, 20), 10, false },
    };
    std::vector<QRectF> taken;
    std::vector<std::pair<QString, QPointF>> written;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (const MapLabel& l : labels)
    {
        // big stations have a name on every line that stops there, and tiles repeat what is near their edge
        const double apart = l.What == MapLabel::Symbol ? 4 : 160;
        if (std::any_of(written.begin(), written.end(), [&](const auto& w)
            { return w.first == l.Text && std::hypot(w.second.x() - l.At.x(), w.second.y() - l.At.y()) < apart; })) continue;

        const Style& s = styles[l.What];
        QFont font("Arial");
        font.setStyleHint(QFont::SansSerif);
        font.setPixelSize(s.Size);
        font.setBold(s.Bold);
        const QFontMetricsF metrics(font);

        // long names go on two lines
        QStringList lines { l.Text };
        if (l.Text.size() > 16)
        {
            int cut = -1;
            for (int i = 1; i < l.Text.size() - 2; i++)
                if (l.Text[i] == ' ' && (cut < 0 || std::abs(i - l.Text.size() / 2) < std::abs(cut - l.Text.size() / 2))) cut = i;
            if (cut > 0) lines = QStringList { l.Text.left(cut), l.Text.mid(cut + 1) };
        }
        double width = 0;
        for (const QString& t : lines) width = std::max(width, metrics.horizontalAdvance(t));
        const double step = s.Size + 1;
        const QRectF box(l.At.x() - width / 2 - 2, l.At.y() - step * lines.size() / 2 - 1, width + 4, step * lines.size() + 2);

        // a little aside if something is there already
        QPointF by;
        bool fits = false;
        for (const QPointF& shift : { QPointF(0, 0), QPointF(0, -step), QPointF(0, step), QPointF(0, -2 * step), QPointF(0, 2 * step) })
        {
            if (l.What == MapLabel::Symbol && !shift.isNull()) break;
            const QRectF there = box.translated(shift);
            if (std::any_of(taken.begin(), taken.end(), [&](const QRectF& t) { return t.intersects(there); })) continue;
            by = shift;
            fits = true;
            break;
        }
        if (!fits) continue;
        taken.push_back(box.translated(by));
        written.emplace_back(l.Text, l.At);

        QPainterPath path;
        for (int i = 0; i < lines.size(); i++)
            path.addText(std::round(l.At.x() + by.x() - metrics.horizontalAdvance(lines[i]) / 2),
                         std::round(box.top() + by.y() + step * (i + 1) - 2), font, lines[i]);
        p.setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.fillPath(path, s.Colour);
    }
    p.restore();
}
