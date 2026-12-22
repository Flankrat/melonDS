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

#ifndef TRANSLATIONS_H
#define TRANSLATIONS_H

#include <memory>
#include <QString>

#include "types.h"

// Translations are patches kept in the "translations" folder next to melonDS's
// configuration, and are applied in memory as a game loads. A BPS patch says which ROM
// it is for. IPS and xdelta patches don't, so their file name must start with the game
// code and a dash ("UZCJ-english.xdelta"); Install() names them that way.
namespace Translations
{

/// The folder, created if it doesn't exist.
QString Folder();

/// Copy a patch into the folder. gamecode is that of the game now inserted, or empty.
/// Returns false with the reason in error.
bool Install(const QString& path, const QString& gamecode, QString& error);

/// Patch a freshly read ROM if there is a translation for it. Returns the name of the
/// one applied, or an empty string with the ROM untouched. warning is set if one was
/// found but didn't apply.
QString Apply(std::unique_ptr<melonDS::u8[]>& rom, melonDS::u32& romlen, QString& warning);

}

#endif // TRANSLATIONS_H
