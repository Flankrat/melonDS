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
#include <cmath>
#include <memory>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QRunnable>
#include <QSaveFile>
#include <QSslSocket>
#include <QStandardPaths>
#include <QThreadPool>

#include "CarNaviLink.h"
#include "NDS.h"
#include "NDSCart/CartRetailNavi.h"
#include "Platform.h"
#include "version.h"

using namespace melonDS;
using melonDS::NDSCart::CarNavi;
using melonDS::NDSCart::CartRetailNavi;
using melonDS::NDSCart::NaviPosition;
using Platform::Log;
using Platform::LogLevel;

// ---- tiles

// roads shift; so do the tiles, a few times a year
static constexpr qint64 TileMaxAgeDays = 60;
static constexpr qint64 RetrySeconds = 20;

GSITiles* GSITiles::Shared()
{
    static GSITiles* tiles = new GSITiles();
    return tiles;
}

GSITiles::GSITiles() : QObject(qApp), Network(new QNetworkAccessManager(this)), Memory(256)
{
    Folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/gsi-tiles";
    if (!QSslSocket::supportsSsl())
        Log(LogLevel::Warn, "Car navi: this build has no TLS, so no maps can be downloaded\n");
}

QString GSITiles::Attribution()
{
    return QStringLiteral("Maps: <a href=\"https://maps.gsi.go.jp/development/ichiran.html\">"
                          "GSI Tiles (\u5730\u7406\u9662\u30BF\u30A4\u30EB)</a>, "
                          "Geospatial Information Authority of Japan");
}

bool GSITiles::English = false;

// their maps with English names end here; from the next zoom on, the names in the vector tiles
// are plenty enough to draw our own
static constexpr int EnglishPictures = 11;
static constexpr int VectorZoom = 16;           // the closest there is

QString GSITiles::Source(const Key& key, bool& vector)
{
    vector = key.English && key.Z > EnglishPictures;
    if (!vector)
        return QStringLiteral("%1/%2/%3/%4.png").arg(QLatin1String(key.English ? "english" : "pale"))
            .arg(key.Z).arg(key.X).arg(key.Y);
    const int nearer = std::max(0, key.Z - VectorZoom);
    return QStringLiteral("experimental_bvmap/%1/%2/%3.pbf").arg(key.Z - nearer).arg(key.X >> nearer).arg(key.Y >> nearer);
}

QString GSITiles::FileFor(const Key& key) const
{
    bool vector;
    const QString source = Source(key, vector);
    // the ordinary ones have always been without a folder of their own
    return Folder + "/" + (key.English ? source : source.mid(source.indexOf('/') + 1));
}

bool GSITiles::Decode(const Key& key, const QByteArray& data, Tile& tile)
{
    bool vector;
    Source(key, vector);
    if (!vector)
    {
        tile.Picture = QImage::fromData(data);
        return !tile.Picture.isNull();
    }
    const int nearer = std::max(0, key.Z - VectorZoom), stretch = 1 << nearer;
    return NaviMap::Draw(data, key.Z - nearer, stretch, { key.X & (stretch - 1), key.Y & (stretch - 1) }, tile.Picture, tile.Labels);
}

GSITiles::State GSITiles::Get(const Key& key, Tile& tile)
{
    const quint64 k = key.Packed();
    if (const Tile* known = Memory.object(k)) { tile = *known; return State::Ready; }
    if (Loading.contains(k)) return State::Loading;

    QFile file(FileFor(key));
    Tile old;
    bool any = false;
    if (file.open(QIODevice::ReadOnly) && Decode(key, file.readAll(), old))
    {
        any = true;
        Memory.insert(k, new Tile(old));
        tile = old;
        if (QFileInfo(file).lastModified().daysTo(QDateTime::currentDateTime()) < TileMaxAgeDays) return State::Ready;
    }

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (Failed.contains(k) && now - Failed[k] < RetrySeconds)
        return any ? State::Ready : State::Missing;

    Load(key, key);
    return any ? State::Ready : State::Loading;
}

void GSITiles::Load(const Key& key, const Key& wanted)
{
    const quint64 k = wanted.Packed();
    bool vector;
    QNetworkRequest request(QUrl("https://cyberjapandata.gsi.go.jp/xyz/" + Source(key, vector)));
    request.setHeader(QNetworkRequest::UserAgentHeader, "melonDS/" MELONDS_VERSION " (Kuruma de DS car navi)");
    QNetworkReply* reply = Network->get(request);
    Loading.insert(k);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, wanted, k]()
    {
        reply->deleteLater();
        const QByteArray data = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        Tile loaded;
        if (data.isEmpty() || !Decode(key, data, loaded))
        {
            if (Failed.isEmpty())
                Log(LogLevel::Warn, "Car navi: no map from %s: %s\n", reply->url().toString().toUtf8().constData(),
                    reply->errorString().toUtf8().constData());
            // better a map in Japanese than none
            if (key.English) { Load({ key.Z, key.X, key.Y, false }, wanted); return; }
            Failed[k] = QDateTime::currentSecsSinceEpoch();
        }
        else
        {
            Failed.remove(k);
            Memory.insert(k, new Tile(loaded));
            const QString path = FileFor(key);
            QDir().mkpath(QFileInfo(path).path());
            QSaveFile out(path);
            if (out.open(QIODevice::WriteOnly)) { out.write(data); out.commit(); }
        }
        Loading.remove(k);
        emit Finished(k);
    });
}

// ---- the link

CarNaviLink::CarNaviLink()
{
    connect(GSITiles::Shared(), &GSITiles::Finished, this, &CarNaviLink::TileFinished);
}

CarNaviLink::~CarNaviLink()
{
    QThreadPool::globalInstance()->waitForDone();
}

void CarNaviLink::Set(bool powered, const NaviPosition& position)
{
    std::lock_guard<std::mutex> hold(Lock);
    Powered = powered;
    Position = position;
    Position.Latitude = std::clamp(Position.Latitude, MinLatitude, MaxLatitude);
    Position.Longitude = std::clamp(Position.Longitude, MinLongitude, MaxLongitude);
    Changed = true;
}

bool CarNaviLink::Get(bool& powered, NaviPosition& position)
{
    std::lock_guard<std::mutex> hold(Lock);
    powered = Powered;
    position = Position;
    return Present;
}

void CarNaviLink::Update(NDS& nds)
{
    auto* cart = nds.GetNDSCart();
    if (!cart || cart->Type() != NDSCart::CartType::RetailNavi)
    {
        if (LastCart)
        {
            StopSound();
            std::lock_guard<std::mutex> hold(Lock);
            LastCart = nullptr;
            Present = false;
        }
        return;
    }

    auto* navi = static_cast<CartRetailNavi*>(cart);
    std::lock_guard<std::mutex> hold(Lock);
    if (cart != LastCart)
    {
        LastCart = cart;
        Present = true;
        Changed = true;
        navi->SetNaviHost(this);
    }
    if (Changed)
    {
        Changed = false;
        navi->SetNavi(Powered, Position);
    }
    else
    {
        // it drives on, and savestates bring their own
        Position = navi->GetNaviPosition();
        Powered = navi->IsNaviPowered();
        // off the edge of the map: turn around
        if (Position.Speed && (Position.Latitude < MinLatitude || Position.Latitude > MaxLatitude ||
                               Position.Longitude < MinLongitude || Position.Longitude > MaxLongitude))
        {
            Position.Latitude = std::clamp(Position.Latitude, MinLatitude, MaxLatitude);
            Position.Longitude = std::clamp(Position.Longitude, MinLongitude, MaxLongitude);
            Position.Heading = (Position.Heading + 180) % 360;
            Changed = true;
        }
    }
}

// ---- maps

static double TileX(double lon, int z) { return (lon + 180) / 360 * (1 << z); }
static double TileY(double lat, int z)
{
    return (1 - std::asinh(std::tan(lat * M_PI / 180)) / M_PI) / 2 * (1 << z);
}

void CarNaviLink::RequestMap(u32 slot, double latitude, double longitude)
{
    if (slot >= NumSlots) return;
    quint64 id;
    {
        std::lock_guard<std::mutex> hold(Lock);
        id = NextID++;
        Results[slot] = {};
        Results[slot].ID = id;
    }
    QMetaObject::invokeMethod(this, [=]() { StartMap((int)slot, id, latitude, longitude); }, Qt::QueuedConnection);
}

bool CarNaviLink::TakeMap(u32 slot, std::vector<u8>& pixels)
{
    if (slot >= NumSlots) return false;
    std::lock_guard<std::mutex> hold(Lock);
    if (!Results[slot].Done) return false;
    pixels = std::move(Results[slot].Pixels);
    Results[slot] = {};
    return !pixels.empty();
}

void CarNaviLink::StartMap(int slot, quint64 id, double latitude, double longitude)
{
    Job& job = Jobs[slot];
    job = {};
    job.ID = id;
    job.Latitude = latitude;
    job.Longitude = longitude;
    job.English = GSITiles::English;

    double north, south, west, east;
    CarNavi::MapPixelPosition(latitude, longitude, 0, 0, north, west);
    CarNavi::MapPixelPosition(latitude, longitude, CarNavi::MapSize - 1, CarNavi::MapSize - 1, south, east);
    // the projections are a hair off parallel, hence the margins
    job.X0 = (int)std::floor(TileX(west, MapZoom) - 0.02);
    job.X1 = (int)std::floor(TileX(east, MapZoom) + 0.02);
    job.Y0 = (int)std::floor(TileY(north, MapZoom) - 0.02);
    job.Y1 = (int)std::floor(TileY(south, MapZoom) + 0.02);

    GSITiles::Tile tile;
    for (int y = job.Y0; y <= job.Y1; y++)
        for (int x = job.X0; x <= job.X1; x++)
        {
            GSITiles::Key key { MapZoom, x, y, job.English };
            if (GSITiles::Shared()->Get(key, tile) == GSITiles::State::Loading) job.Waiting.insert(key.Packed());
        }
    if (job.Waiting.isEmpty()) Compose(slot);
}

void CarNaviLink::TileFinished(quint64 packedkey)
{
    for (int slot = 0; slot < NumSlots; slot++)
        if (Jobs[slot].ID && Jobs[slot].Waiting.remove(packedkey) && Jobs[slot].Waiting.isEmpty())
            Compose(slot);
}

void CarNaviLink::Compose(int slot)
{
    const Job job = Jobs[slot];
    Jobs[slot] = {};

    // tiles that could not be loaded (much of the sea has none) stay white
    const int w = job.X1 - job.X0 + 1, h = job.Y1 - job.Y0 + 1;
    auto whole = std::make_shared<QImage>(w * 256, h * 256, QImage::Format_RGB32);
    whole->fill(Qt::white);
    auto labels = std::make_shared<std::vector<MapLabel>>();
    QPainter paint(whole.get());
    bool any = false;
    for (int i = 0; i < w * h; i++)
    {
        GSITiles::Tile tile;
        if (GSITiles::Shared()->Get({ MapZoom, job.X0 + i % w, job.Y0 + i / w, job.English }, tile) != GSITiles::State::Ready) continue;
        const QPoint corner(i % w * 256, i / w * 256);
        paint.drawImage(corner, tile.Picture);
        for (MapLabel& l : tile.Labels)
        {
            l.At += corner;
            labels->push_back(l);
        }
        any = true;
    }
    paint.end();
    // with nothing at all to show, the unit draws its own blank grid
    if (!any) return;

    // a million pixels: not on the UI thread
    QThreadPool::globalInstance()->start(QRunnable::create([=]()
    {
        if (!labels->empty())
        {
            QPainter over(whole.get());
            NaviMap::DrawLabels(over, *labels);
        }

        constexpr int size = CarNavi::MapSize;
        std::vector<u8> pixels((size_t)size * size, CarNavi::NearestColor(255, 255, 255));
        QHash<QRgb, u8> palette;

        // straight lines on one are as good as straight on the other over two kilometres,
        // so it is enough to place every sixteenth pixel
        constexpr int step = 16;
        auto place = [&](int x, int y, double& tx, double& ty)
        {
            double lat, lon;
            CarNavi::MapPixelPosition(job.Latitude, job.Longitude, x, y, lat, lon);
            tx = (TileX(lon, MapZoom) - job.X0) * 256;
            ty = (TileY(lat, MapZoom) - job.Y0) * 256;
        };
        for (int by = 0; by < size; by += step)
            for (int bx = 0; bx < size; bx += step)
            {
                double x00, y00, x10, y10, x01, y01;
                place(bx, by, x00, y00);
                place(bx + step, by, x10, y10);
                place(bx, by + step, x01, y01);
                for (int y = 0; y < step; y++)
                    for (int x = 0; x < step; x++)
                    {
                        const int px = (int)(x00 + (x10 - x00) * x / step + (x01 - x00) * y / step);
                        const int py = (int)(y00 + (y10 - y00) * x / step + (y01 - y00) * y / step);
                        if (px < 0 || py < 0 || px >= w * 256 || py >= h * 256) continue;
                        const QRgb rgb = whole->pixel(px, py);
                        auto known = palette.constFind(rgb);
                        const u8 c = known != palette.constEnd() ? *known :
                            *palette.insert(rgb, CarNavi::NearestColor(qRed(rgb), qGreen(rgb), qBlue(rgb)));
                        pixels[(by + y) * size + bx + x] = c;
                    }
            }

        std::lock_guard<std::mutex> hold(Lock);
        if (Results[slot].ID != job.ID) return;             // replaced meanwhile
        Results[slot].Pixels = std::move(pixels);
        Results[slot].Done = true;
    }));
}

// ---- sound

void CarNaviLink::PlaySound(const s16* samples, u32 count, u32 rate)
{
    std::lock_guard<std::mutex> hold(SoundLock);
    SoundRate = rate;
    // the game sends ahead, but never this far, unless nothing is playing it (no audio device)
    if (Sound.size() > rate * 60) Sound.clear();
    Sound.insert(Sound.end(), samples, samples + count);
}

void CarNaviLink::StopSound()
{
    std::lock_guard<std::mutex> hold(SoundLock);
    Sound.clear();
    SoundPos = 0;
}

void CarNaviLink::MixAudio(s16* stereo, int count, int rate)
{
    std::lock_guard<std::mutex> hold(SoundLock);
    if (Sound.empty() || rate <= 0) return;

    const double step = (double)SoundRate / rate;
    int i = 0;
    for (; i < count; i++)
    {
        const size_t at = (size_t)SoundPos;
        if (at >= Sound.size()) break;
        const double frac = SoundPos - at;
        const double a = Sound[at], b = at + 1 < Sound.size() ? Sound[at + 1] : a;
        const s32 v = (s32)(a + (b - a) * frac);
        stereo[i * 2] = (s16)std::clamp(stereo[i * 2] + v, -32768, 32767);
        stereo[i * 2 + 1] = (s16)std::clamp(stereo[i * 2 + 1] + v, -32768, 32767);
        SoundPos += step;
    }
    const size_t used = std::min((size_t)SoundPos, Sound.size());
    Sound.erase(Sound.begin(), Sound.begin() + used);
    SoundPos = Sound.empty() ? 0 : SoundPos - used;
}
