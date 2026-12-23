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

#include <QCheckBox>
#include <QComboBox>
#include <QDial>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "CarNaviDialog.h"
#include "CarNaviLink.h"
#include "Config.h"
#include "EmuInstance.h"
#include "Window.h"

using melonDS::NDSCart::NaviPosition;

// ---- the map

NaviMapView::NaviMapView(QWidget* parent) : QWidget(parent)
{
    setMinimumSize(360, 260);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::CrossCursor);
    connect(GSITiles::Shared(), &GSITiles::Finished, this, QOverload<>::of(&QWidget::update));
    Middle = ToWorld(35.681236, 139.767125);
}

QPointF NaviMapView::ToWorld(double latitude, double longitude) const
{
    const double size = 256.0 * (1 << Zoom);
    return { (longitude + 180) / 360 * size, (1 - std::asinh(std::tan(latitude * M_PI / 180)) / M_PI) / 2 * size };
}

QPointF NaviMapView::FromWorld(QPointF world) const
{
    const double size = 256.0 * (1 << Zoom);
    return { world.x() / size * 360 - 180, std::atan(std::sinh(M_PI * (1 - 2 * world.y() / size))) * 180 / M_PI };
}

void NaviMapView::Clamp()
{
    const QPointF nw = ToWorld(CarNaviLink::MaxLatitude, CarNaviLink::MinLongitude);
    const QPointF se = ToWorld(CarNaviLink::MinLatitude, CarNaviLink::MaxLongitude);
    Middle.setX(std::clamp(Middle.x(), nw.x(), se.x()));
    Middle.setY(std::clamp(Middle.y(), nw.y(), se.y()));
}

void NaviMapView::SetCar(double latitude, double longitude, int heading, bool on)
{
    if (latitude == CarLatitude && longitude == CarLongitude && heading == CarHeading && on == CarOn) return;
    CarLatitude = latitude;
    CarLongitude = longitude;
    CarHeading = heading;
    CarOn = on;
    if (Follow) { Middle = ToWorld(latitude, longitude); Clamp(); }
    update();
}

void NaviMapView::Center(double latitude, double longitude, int zoom)
{
    if (zoom) Zoom = zoom;
    Middle = ToWorld(latitude, longitude);
    Clamp();
    update();
}

void NaviMapView::ZoomBy(int steps, QPointF at)
{
    const int zoom = std::clamp(Zoom + steps, GSITiles::MinZoom, GSITiles::MaxZoom);
    if (zoom == Zoom) return;
    // whatever is under the pointer stays there
    const QPointF offset = at - QPointF(width() / 2.0, height() / 2.0);
    const double scale = std::pow(2.0, zoom - Zoom);
    Middle = (Middle + offset) * scale - offset;
    Zoom = zoom;
    if (Follow) Middle = ToWorld(CarLatitude, CarLongitude);
    Clamp();
    update();
}

void NaviMapView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(222, 232, 240));

    const QPointF corner = Middle - QPointF(width() / 2.0, height() / 2.0);
    const int x0 = (int)std::floor(corner.x() / 256), x1 = (int)std::floor((corner.x() + width()) / 256);
    const int y0 = (int)std::floor(corner.y() / 256), y1 = (int)std::floor((corner.y() + height()) / 256);
    bool missing = false;
    std::vector<MapLabel> labels;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            if (x < 0 || y < 0 || x >= (1 << Zoom) || y >= (1 << Zoom)) continue;
            GSITiles::Tile tile;
            const auto state = GSITiles::Shared()->Get({ Zoom, x, y, GSITiles::English }, tile);
            if (state == GSITiles::State::Ready)
            {
                const QPointF at(std::round(x * 256 - corner.x()), std::round(y * 256 - corner.y()));
                p.drawImage(at, tile.Picture);
                for (MapLabel& l : tile.Labels)
                {
                    l.At += at;
                    labels.push_back(l);
                }
            }
            else if (state == GSITiles::State::Missing) missing = true;
        }
    if (!labels.empty()) NaviMap::DrawLabels(p, std::move(labels));

    p.setRenderHint(QPainter::Antialiasing);
    p.save();
    p.translate(ToWorld(CarLatitude, CarLongitude) - corner);
    p.rotate(CarHeading);
    QPainterPath arrow;
    arrow.moveTo(0, -15);
    arrow.lineTo(10, 12);
    arrow.lineTo(0, 6);
    arrow.lineTo(-10, 12);
    arrow.closeSubpath();
    p.setPen(QPen(Qt::white, 2.5));
    p.setBrush(CarOn ? QColor(214, 44, 44) : QColor(120, 120, 120));
    p.drawPath(arrow);
    p.restore();

    if (missing)
    {
        const QRect box(8, 8, width() - 16, 24);
        p.fillRect(box, QColor(255, 255, 255, 210));
        p.setPen(Qt::black);
        p.drawText(box, Qt::AlignCenter, tr("Part of the map could not be downloaded."));
    }
}

void NaviMapView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    PressedAt = event->pos();
    MiddleThen = Middle;
    Moved = false;
}

void NaviMapView::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) return;
    const QPointF by = QPointF(event->pos()) - PressedAt;
    if (!Moved && by.manhattanLength() < 6) return;
    if (!Moved) { Moved = true; Follow = false; emit Dragged(); }
    Middle = MiddleThen - by;
    Clamp();
    update();
}

void NaviMapView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || Moved) return;
    const QPointF at = FromWorld(Middle + QPointF(event->pos()) - QPointF(width() / 2.0, height() / 2.0));
    emit Picked(at.y(), at.x());
}

void NaviMapView::wheelEvent(QWheelEvent* event)
{
    if (event->angleDelta().y()) ZoomBy(event->angleDelta().y() > 0 ? 1 : -1, event->position());
    event->accept();
}

// ---- the window

struct Place { const char* Name; double Latitude, Longitude; };

// north to south
static const Place Places[] =
{
    { "Sapporo (\u672D\u5E4C)", 43.0687, 141.3508 },
    { "Hakodate (\u51FD\u9928)", 41.7737, 140.7264 },
    { "Aomori (\u9752\u68EE)", 40.8291, 140.7345 },
    { "Sendai (\u4ED9\u53F0)", 38.2602, 140.8825 },
    { "Niigata (\u65B0\u6F5F)", 37.9122, 139.0618 },
    { "Nikko, Toshogu (\u65E5\u5149\u6771\u7167\u5BAE)", 36.7581, 139.5989 },
    { "Nagano, Zenkoji (\u5584\u5149\u5BFA)", 36.6610, 138.1877 },
    { "Kanazawa (\u91D1\u6CA2)", 36.5780, 136.6478 },
    { "Tokyo Station (\u6771\u4EAC\u99C5)", 35.681236, 139.767125 },
    { "Tokyo Tower (\u6771\u4EAC\u30BF\u30EF\u30FC)", 35.658581, 139.745433 },
    { "Tokyo, Asakusa (\u6D45\u8349)", 35.7118, 139.7966 },
    { "Tokyo, Shibuya (\u6E0B\u8C37)", 35.6580, 139.7016 },
    { "Yokohama (\u6A2A\u6D5C)", 35.4657, 139.6223 },
    { "Kamakura (\u938C\u5009)", 35.3192, 139.5505 },
    { "Hakone-Yumoto (\u7BB1\u6839\u6E6F\u672C)", 35.2333, 139.1036 },
    { "Mount Fuji, 5th station (\u5BCC\u58EB\u5C71\u4E94\u5408\u76EE)", 35.3950, 138.7331 },
    { "Nagoya (\u540D\u53E4\u5C4B)", 35.1709, 136.8815 },
    { "Ise Grand Shrine (\u4F0A\u52E2\u795E\u5BAE)", 34.4550, 136.7253 },
    { "Kyoto, Nintendo (\u4EFB\u5929\u5802\u672C\u793E)", 34.9697, 135.7562 },
    { "Kyoto Station (\u4EAC\u90FD\u99C5)", 34.9858, 135.7588 },
    { "Nara Park (\u5948\u826F\u516C\u5712)", 34.6851, 135.8430 },
    { "Osaka (\u5927\u962A)", 34.7025, 135.4959 },
    { "Kobe (\u795E\u6238)", 34.6946, 135.1956 },
    { "Himeji Castle (\u59EB\u8DEF\u57CE)", 34.8394, 134.6939 },
    { "Okayama (\u5CA1\u5C71)", 34.6664, 133.9178 },
    { "Hiroshima (\u5E83\u5CF6)", 34.3955, 132.4536 },
    { "Takamatsu (\u9AD8\u677E)", 34.3506, 134.0466 },
    { "Matsuyama, Dogo Onsen (\u9053\u5F8C\u6E29\u6CC9)", 33.8521, 132.7864 },
    { "Fukuoka, Hakata (\u535A\u591A)", 33.5898, 130.4207 },
    { "Nagasaki (\u9577\u5D0E)", 32.7520, 129.8691 },
    { "Kumamoto (\u718A\u672C)", 32.8064, 130.7056 },
    { "Kagoshima (\u9E7F\u5150\u5CF6)", 31.5840, 130.5414 },
    { "Okinawa, Naha (\u90A3\u8987)", 26.2124, 127.6792 },
};

CarNaviDialog* CarNaviDialog::currentDlg = nullptr;

CarNaviDialog::CarNaviDialog(QWidget* parent) : QDialog(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Car navigation - melonDS"));
    emuInstance = ((MainWindow*)parent)->getEmuInstance();

    chkPower = new QCheckBox(tr("Navigation unit switched on"));
    chkPower->setToolTip(tr("Kuruma de DS connects to this unit over Bluetooth, and gets its position and maps from it."));

    chkEnglish = new QCheckBox(tr("Map names in English"));
    chkEnglish->setToolTip(tr("Draws the maps, here and in the game, with names in Latin letters.\n"
                              "The game asks for new maps as the car moves on."));
    chkEnglish->setChecked(GSITiles::English);

    cbPlace = new QComboBox;
    cbPlace->setMaxVisibleItems(20);
    cbPlace->addItem(tr("Go to..."));
    for (const Place& place : Places) cbPlace->addItem(QString::fromUtf8(place.Name));

    auto coordinate = [](double min, double max)
    {
        auto* box = new QDoubleSpinBox;
        box->setDecimals(6);
        box->setRange(min, max);
        box->setSingleStep(0.001);
        box->setKeyboardTracking(false);
        return box;
    };
    spnLatitude = coordinate(CarNaviLink::MinLatitude, CarNaviLink::MaxLatitude);
    spnLongitude = coordinate(CarNaviLink::MinLongitude, CarNaviLink::MaxLongitude);

    sldSpeed = new QSlider(Qt::Horizontal);
    sldSpeed->setRange(0, 120);
    sldSpeed->setPageStep(10);
    lblSpeed = new QLabel;
    lblSpeed->setMinimumWidth(fontMetrics().horizontalAdvance("000 km/h"));
    dlHeading = new QDial;
    dlHeading->setRange(0, 359);
    dlHeading->setWrapping(true);
    dlHeading->setFixedSize(72, 72);
    lblHeading = new QLabel;

    btnFollow = new QPushButton(tr("Follow car"));
    btnFollow->setCheckable(true);
    btnFollow->setChecked(true);
    btnFollow->setAutoDefault(false);
    auto* btnIn = new QPushButton("+");
    auto* btnOut = new QPushButton(QString::fromUtf8("\u2212"));
    for (auto* b : { btnIn, btnOut }) { b->setFixedWidth(32); b->setAutoDefault(false); }

    map = new NaviMapView(this);
    auto* credit = new QLabel(GSITiles::Attribution());
    credit->setOpenExternalLinks(true);

    lblStatus = new QLabel;
    lblStatus->setWordWrap(true);
    lblStatus->setMinimumWidth(210);

    auto* where = new QGroupBox(tr("Position"));
    auto* form = new QFormLayout(where);
    form->addRow(cbPlace);
    form->addRow(tr("Latitude"), spnLatitude);
    form->addRow(tr("Longitude"), spnLongitude);
    auto* hint = new QLabel(tr("Or click on the map. The game only knows Japan."));
    hint->setWordWrap(true);
    form->addRow(hint);

    auto* drive = new QGroupBox(tr("Driving"));
    auto* driving = new QVBoxLayout(drive);
    auto* speed = new QHBoxLayout;
    speed->addWidget(sldSpeed);
    speed->addWidget(lblSpeed);
    driving->addLayout(speed);
    auto* heading = new QHBoxLayout;
    heading->addWidget(dlHeading);
    heading->addWidget(lblHeading, 1);
    driving->addLayout(heading);

    auto* side = new QVBoxLayout;
    side->addWidget(chkPower);
    side->addWidget(chkEnglish);
    side->addWidget(where);
    side->addWidget(drive);
    side->addWidget(lblStatus);
    side->addStretch();

    auto* under = new QHBoxLayout;
    under->addWidget(btnFollow);
    under->addWidget(btnIn);
    under->addWidget(btnOut);
    under->addStretch();
    under->addWidget(credit);

    auto* right = new QVBoxLayout;
    right->addWidget(map, 1);
    right->addLayout(under);

    auto* all = new QHBoxLayout(this);
    all->addLayout(side);
    all->addLayout(right, 1);

    ShowState();
    map->Center(spnLatitude->value(), spnLongitude->value(), 14);

    connect(chkPower, &QCheckBox::toggled, this, [this]() { Apply(); });
    connect(chkEnglish, &QCheckBox::toggled, this, [this](bool on)
    {
        GSITiles::English = on;
        emuInstance->getLocalConfig().SetBool("CarNavi.EnglishMap", on);
        Config::Save();
        map->update();
    });
    connect(sldSpeed, &QSlider::valueChanged, this, [this]() { Apply(); });
    connect(dlHeading, &QDial::valueChanged, this, [this]() { Apply(); });
    connect(spnLatitude, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() { Apply(); });
    connect(spnLongitude, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() { Apply(); });
    connect(cbPlace, QOverload<int>::of(&QComboBox::activated), this, [this](int i)
    {
        if (i <= 0) return;
        Go(Places[i - 1].Latitude, Places[i - 1].Longitude);
        map->Center(Places[i - 1].Latitude, Places[i - 1].Longitude);
        cbPlace->setCurrentIndex(0);
    });
    connect(map, &NaviMapView::Picked, this, &CarNaviDialog::Go);
    connect(map, &NaviMapView::Dragged, this, [this]() { btnFollow->setChecked(false); });
    connect(btnFollow, &QPushButton::toggled, this, [this](bool on)
    {
        map->SetFollow(on);
        if (on) map->Center(spnLatitude->value(), spnLongitude->value());
    });
    connect(btnIn, &QPushButton::clicked, this, [this]() { map->ZoomBy(1, QPointF(map->width() / 2.0, map->height() / 2.0)); });
    connect(btnOut, &QPushButton::clicked, this, [this]() { map->ZoomBy(-1, QPointF(map->width() / 2.0, map->height() / 2.0)); });

    startTimer(100);
}

CarNaviDialog::~CarNaviDialog()
{
    Save();
    currentDlg = nullptr;
}

void CarNaviDialog::Go(double latitude, double longitude)
{
    showing = true;
    spnLatitude->setValue(latitude);
    spnLongitude->setValue(longitude);
    showing = false;
    Apply();
}

void CarNaviDialog::Apply()
{
    if (showing) return;
    NaviPosition position;
    position.Latitude = spnLatitude->value();
    position.Longitude = spnLongitude->value();
    position.Heading = (melonDS::u32)(dlHeading->value() + 180) % 360;
    position.Speed = (melonDS::u32)sldSpeed->value();
    emuInstance->carNavi.Set(chkPower->isChecked(), position);
    ShowState();
    Save();
}

void CarNaviDialog::ShowState()
{
    bool powered;
    NaviPosition position;
    const bool present = emuInstance->carNavi.Get(powered, position);

    showing = true;
    chkPower->setChecked(powered);
    if (!spnLatitude->hasFocus() || !position.Speed) spnLatitude->setValue(position.Latitude);
    if (!spnLongitude->hasFocus() || !position.Speed) spnLongitude->setValue(position.Longitude);
    sldSpeed->setValue((int)position.Speed);
    dlHeading->setValue((int)(position.Heading + 180) % 360);     // the dial's zero is at the bottom
    showing = false;

    static const char* const points[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    lblSpeed->setText(position.Speed ? QString("%1 km/h").arg(position.Speed) : tr("Parked"));
    lblHeading->setText(tr("Heading %1\u00B0 %2").arg(position.Heading).arg(points[(position.Heading + 22) / 45 % 8]));
    lblStatus->setText(present ? QString() :
        tr("Only Kuruma de DS uses this unit. It will find it here once it runs."));
    map->SetCar(position.Latitude, position.Longitude, (int)position.Heading, powered);
}

void CarNaviDialog::Save()
{
    emuInstance->saveCarNavi();
}

void CarNaviDialog::timerEvent(QTimerEvent*)
{
    // typing takes a while; do not write over it
    if (spnLatitude->hasFocus() || spnLongitude->hasFocus())
    {
        bool powered;
        NaviPosition position;
        emuInstance->carNavi.Get(powered, position);
        map->SetCar(position.Latitude, position.Longitude, (int)position.Heading, powered);
        return;
    }
    if (!sldSpeed->isSliderDown() && !dlHeading->isSliderDown()) ShowState();
}
