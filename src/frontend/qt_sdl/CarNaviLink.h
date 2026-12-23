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

#ifndef CARNAVILINK_H
#define CARNAVILINK_H

#include <atomic>
#include <deque>
#include <mutex>
#include <vector>

#include <QCache>
#include <QImage>
#include <QObject>
#include <QSet>

#include "CarNaviMap.h"
#include "NDSCart/CarNavi.h"

class QNetworkAccessManager;
namespace melonDS { class NDS; }

/// Map tiles of the Geospatial Information Authority of Japan, kept in memory and on disk.
/// Lives on the UI thread. Tiles are 256 pixels, numbered like everyone's web maps.
class GSITiles : public QObject
{
    Q_OBJECT

public:
    static GSITiles* Shared();

    static constexpr int MinZoom = 5;
    static constexpr int MaxZoom = 18;

    /// The credit their terms ask for wherever the maps are shown, as rich text.
    static QString Attribution();

    struct Key
    {
        int Z, X, Y;
        bool English = false;           // names in Latin letters
        bool operator==(const Key& o) const { return Z == o.Z && X == o.X && Y == o.Y && English == o.English; }
        [[nodiscard]] quint64 Packed() const
        {
            return ((quint64)English << 63) | ((quint64)Z << 56) | ((quint64)X << 28) | (quint64)Y;
        }
    };

    /// Whether maps should come with names in Latin letters.
    static bool English;

    enum class State { Ready, Loading, Missing };

    struct Tile
    {
        QImage Picture;
        std::vector<MapLabel> Labels;   // to be drawn over all tiles together
    };

    /// Get a tile, or start loading it; Finished() follows.
    State Get(const Key& key, Tile& tile);

signals:
    void Finished(quint64 packedkey);

private:
    GSITiles();
    [[nodiscard]] QString FileFor(const Key& key) const;
    /// Which file of theirs has this tile, and whether we draw it ourselves.
    static QString Source(const Key& key, bool& vector);
    static bool Decode(const Key& key, const QByteArray& data, Tile& tile);
    void Load(const Key& key, const Key& wanted);

    QNetworkAccessManager* Network;
    QString Folder;
    QCache<quint64, Tile> Memory;
    QSet<quint64> Loading;
    QHash<quint64, qint64> Failed;      // when; tried again after a while
};

/// Connects Kuruma de DS's car navigation unit to the outside: where the car is, the
/// maps it shows, and the car's speakers. One per emulator instance.
class CarNaviLink : public QObject, public melonDS::NDSCart::NaviHost
{
    Q_OBJECT

public:
    CarNaviLink();
    ~CarNaviLink() override;

    // japan, with its outlying islands
    static constexpr double MinLatitude = 20.4, MaxLatitude = 45.6;
    static constexpr double MinLongitude = 122.9, MaxLongitude = 154.0;

    // --- any thread

    void Set(bool powered, const melonDS::NDSCart::NaviPosition& position);
    /// Where the car is now, having driven on since Set(). False if no game with a unit runs.
    bool Get(bool& powered, melonDS::NDSCart::NaviPosition& position);

    /// Add the speakers' sound to a buffer of stereo samples.
    void MixAudio(melonDS::s16* stereo, int count, int rate);

    // --- the emulation thread

    /// Call before every frame.
    void Update(melonDS::NDS& nds);

    void RequestMap(melonDS::u32 slot, double latitude, double longitude) override;
    bool TakeMap(melonDS::u32 slot, std::vector<melonDS::u8>& pixels) override;
    void PlaySound(const melonDS::s16* samples, melonDS::u32 count, melonDS::u32 rate) override;
    void StopSound() override;

private slots:
    void StartMap(int slot, quint64 id, double latitude, double longitude);
    void TileFinished(quint64 packedkey);

private:
    static constexpr int NumSlots = 8;
    static constexpr int MapZoom = 16;

    struct Job
    {
        quint64 ID = 0;                 // 0: none
        double Latitude = 0, Longitude = 0;
        bool English = false;
        int X0 = 0, Y0 = 0, X1 = 0, Y1 = 0;
        QSet<quint64> Waiting;
    };
    Job Jobs[NumSlots];                 // UI thread only
    void Compose(int slot);

    std::mutex Lock;
    bool Powered = true;
    melonDS::NDSCart::NaviPosition Position;
    bool Changed = true;
    bool Present = false;
    void* LastCart = nullptr;

    struct Result
    {
        quint64 ID = 0;
        bool Done = false;
        std::vector<melonDS::u8> Pixels;
    };
    Result Results[NumSlots];
    quint64 NextID = 1;

    std::mutex SoundLock;
    std::deque<melonDS::s16> Sound;
    melonDS::u32 SoundRate = 11025;
    double SoundPos = 0;
};

#endif
