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

#ifndef CARNAVIDIALOG_H
#define CARNAVIDIALOG_H

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDial;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
class EmuInstance;

/// A map to drag, zoom and click on.
class NaviMapView : public QWidget
{
    Q_OBJECT

public:
    explicit NaviMapView(QWidget* parent);

    void SetCar(double latitude, double longitude, int heading, bool on);
    void Center(double latitude, double longitude, int zoom = 0);
    void ZoomBy(int steps, QPointF at);
    void SetFollow(bool follow) { Follow = follow; }

    [[nodiscard]] QSize sizeHint() const override { return { 560, 420 }; }

signals:
    void Picked(double latitude, double longitude);
    void Dragged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    [[nodiscard]] QPointF ToWorld(double latitude, double longitude) const;     // pixels at this zoom
    [[nodiscard]] QPointF FromWorld(QPointF world) const;                       // x: longitude, y: latitude
    void Clamp();

    int Zoom = 13;
    QPointF Middle;
    double CarLatitude = 0, CarLongitude = 0;
    int CarHeading = 0;
    bool CarOn = true;
    bool Follow = true;
    QPointF PressedAt;
    QPointF MiddleThen;
    bool Moved = false;
};

/// Kuruma de DS's car navigation unit: whether it is on, and where the car is.
class CarNaviDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CarNaviDialog(QWidget* parent);
    ~CarNaviDialog() override;

    static CarNaviDialog* currentDlg;
    static CarNaviDialog* openDlg(QWidget* parent)
    {
        if (currentDlg)
        {
            currentDlg->activateWindow();
            return currentDlg;
        }

        currentDlg = new CarNaviDialog(parent);
        currentDlg->show();
        return currentDlg;
    }

protected:
    void timerEvent(QTimerEvent* event) override;

private:
    void Go(double latitude, double longitude);
    void Apply();
    void ShowState();
    void Save();

    EmuInstance* emuInstance;

    QCheckBox* chkPower;
    QCheckBox* chkEnglish;
    QComboBox* cbPlace;
    QDoubleSpinBox* spnLatitude;
    QDoubleSpinBox* spnLongitude;
    QSlider* sldSpeed;
    QLabel* lblSpeed;
    QDial* dlHeading;
    QLabel* lblHeading;
    QPushButton* btnFollow;
    QLabel* lblStatus;
    NaviMapView* map;
    bool showing = false;
};

#endif
