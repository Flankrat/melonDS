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

#include <cstring>
#include <vector>

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "Translations.h"
#include "CRC32.h"
#include "ROMPatch.h"
#include "main.h"

using namespace melonDS;

namespace Translations
{

static bool ReadFile(const QString& path, QByteArray& data)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    data = f.readAll();
    return f.error() == QFileDevice::NoError;
}

QString Folder()
{
    QDir dir(emuDirectory);
    dir.mkpath("translations");
    return dir.filePath("translations");
}

bool Install(const QString& path, const QString& gamecode, QString& error)
{
    QByteArray data;
    if (!ReadFile(path, data))
    {
        error = "Could not read the translation file.";
        return false;
    }

    QString name = QFileInfo(path).fileName();
    switch (ROMPatch::Detect((const u8*)data.constData(), data.size()))
    {
    case ROMPatch::Format::Unknown:
        error = "This is not a BPS, IPS or xdelta patch.";
        return false;

    case ROMPatch::Format::BPS:
        break;

    default:
        if (gamecode.isEmpty())
        {
            error = "This kind of patch doesn't say which game it is for.\n"
                    "Open the game first, then install the translation.";
            return false;
        }
        if (!name.startsWith(gamecode + "-")) name = gamecode + "-" + name;
        break;
    }

    QString dest = QDir(Folder()).filePath(name);
    if (QFileInfo(dest) == QFileInfo(path)) return true;    // already in the folder

    QFile out(dest);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size())
    {
        error = "Could not write to the translations folder:\n" + Folder();
        return false;
    }
    return true;
}

QString Apply(std::unique_ptr<u8[]>& rom, u32& romlen, QString& warning)
{
    if (romlen < 0x200) return "";

    QDir dir(Folder());
    const QStringList files = dir.entryList(QDir::Files, QDir::Name);
    if (files.isEmpty()) return "";

    const QString prefix = QString::fromLatin1((const char*)&rom[0x0C], 4) + "-";
    const u32 romcrc = CRC32(rom.get(), (int)romlen);

    for (const QString& name : files)
    {
        QByteArray data;
        if (!ReadFile(dir.filePath(name), data)) continue;

        const u8* patch = (const u8*)data.constData();
        ROMPatch::Format format = ROMPatch::Detect(patch, data.size());
        if (format == ROMPatch::Format::Unknown) continue;

        bool named = name.startsWith(prefix);
        bool match = (format == ROMPatch::Format::BPS)
            ? ROMPatch::BPSMatches(patch, data.size(), romlen, romcrc)
            : named;
        if (!match)
        {
            if (named) warning = name + " is damaged, or for a different version of this game";
            continue;
        }

        std::vector<u8> out;
        std::string error;
        if (!ROMPatch::Apply(patch, data.size(), rom.get(), romlen, out, error) || out.size() < 0x200)
        {
            warning = name + ": " + QString::fromStdString(error);
            continue;
        }

        rom = std::make_unique<u8[]>(out.size());
        memcpy(rom.get(), out.data(), out.size());
        romlen = (u32)out.size();
        warning = "";
        return name;
    }

    return "";
}

}
