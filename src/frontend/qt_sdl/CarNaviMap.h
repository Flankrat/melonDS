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

#ifndef CARNAVIMAP_H
#define CARNAVIMAP_H

#include <vector>

#include <QByteArray>
#include <QImage>
#include <QPointF>
#include <QString>

class QPainter;

/// A name on the map.
struct MapLabel
{
    enum Kind { Station, City, Town, Water, Nature, Transport, Place, Symbol };     // most important first
    Kind What = Place;
    QString Text;
    QPointF At;         // its middle, in pixels
};

/// Draws maps with their names in Latin letters.
///
/// The usual map pictures of the Geospatial Information Authority of Japan have Japanese names
/// painted into them. Their vector tiles hold the roads and the names as data, most names
/// with their reading in kana. So the map can be drawn here, and the readings spelled out.
namespace NaviMap
{
    /// Draw a vector tile (already unpacked) as a picture of 256 pixels, without the names, which
    /// may reach into the next tile. Part tells which corner to draw when the tile is stretched to
    /// Stretch times its size. False if this is no such tile.
    bool Draw(const QByteArray& data, int zoom, int stretch, QPoint part, QImage& picture, std::vector<MapLabel>& labels);

    /// Write names over a map, as many as fit. The labels of all its tiles belong in one call.
    void DrawLabels(QPainter& painter, std::vector<MapLabel> labels);

    /// A name in English as far as it can be: "\u6771\u4EAC\u99C5", "\u3068\u3046\u304D\u3087\u3046\u3048\u304D" -> "Tokyo Sta."
    QString Translate(const QString& name, const QString& reading);

    /// Kana to Hepburn romanization, without marks for long vowels. The name itself, when known,
    /// tells some long vowels from two that only happen to meet.
    QString Romanize(const QString& kana, const QString& name = {});
}

#endif
