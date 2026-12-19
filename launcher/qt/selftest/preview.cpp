// SPDX-License-Identifier: GPL-3.0-only
#include "app/window.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QJsonArray>
#include <QLineEdit>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>

namespace Yarn {
bool Window::preview(const QString& directory) {
    if(!directory.isEmpty() && !QDir().mkpath(directory))return false;
#ifdef Q_OS_MACOS
    ready=true;
    show();
    navigate(Home);
    activateWindow();
    play->setFocus(Qt::MouseFocusReason);
    QApplication::processEvents();
    if (!play->hasFocus()) return false;
    play->click();
    if (page != Install) return false;
#endif
    ready=true;model={{"installed",true},{"verified",true},{"data","disc/DATA"},{"saves","local/user/nand/title/00010000/524b3545/data"},
        {"executable","WiiCompiled"},{"settings","local/user/settings.toml"},{"build",QJsonObject{{"revision","preview"},{"compiler","C++"}}}};
    config={{"scale",1},{"aa",0},{"volume",80},{"pointer",1},{"tiltSource",0},{"gain",1},{"deadzone",.008},{"sensitivity",1.5},
            {"stick",.5},{"trigger",.5}};
    QJsonArray rows;
    rows.append(QJsonArray{"Move up","D-pad Up","Up"});rows.append(QJsonArray{"Jump / Confirm","South (A / Cross)","Space"});
    model["bindings"]=rows;show();
    const QString backupLabel=QString::fromUtf8("Before the boss / 中文 <backup>");
    model["saveFound"]=true;
    model["backups"]=QJsonArray{QJsonObject{{"name","1763830000000000"},{"timestamp","2026-11-22 12:00:00"},{"label",backupLabel}},
                                QJsonObject{{"name","1763820000000000"},{"timestamp","2026-11-22 09:00:00"}}};
    for(int i=0;i<3;++i) {
        setLanguage(i);
        for(int compact=0;compact<2;++compact) {
            resize(compact?640:1120,compact?520:685);
            for(int j=0;j<Count;++j) {
                navigate(static_cast<Page>(j));QApplication::processEvents();
                if(j==Display && sheet->findChildren<QComboBox*>().size()!=2)return false;
                if(j==Saves) {
                    auto* name=sheet->findChild<QLineEdit*>("backupName");
                    auto* create=sheet->findChild<QPushButton*>("createBackup");
                    if(!name || !create || !name->isEnabled() || create->isEnabled())return false;
                    name->setText("   ");if(create->isEnabled())return false;
                    name->setText(backupLabel);if(!create->isEnabled())return false;
                    bool found=false;
                    for(auto* text:sheet->findChildren<QLabel*>())
                        if(text->text()==backupLabel && text->textFormat()==Qt::PlainText)found=true;
                    if(!found)return false;
                    model["running"]=true;navigate(Saves);
                    if(sheet->findChild<QLineEdit*>("backupName")->isEnabled() ||
                       sheet->findChild<QPushButton*>("createBackup")->isEnabled())return false;
                    model["running"]=false;model["saveFound"]=false;navigate(Saves);
                    if(sheet->findChild<QLineEdit*>("backupName")->isEnabled())return false;
                    model["saveFound"]=true;navigate(Saves);QApplication::processEvents();
                    if(sheet->minimumSizeHint().width()>scroll->viewport()->width())return false;
                }
                const auto snapshot=grab();
                if(snapshot.isNull())return false;
                constexpr std::array fileNames{"home","install","graphics","bindings","saves","diagnostics","basic","controller"};
                if(!directory.isEmpty()) {
                    const auto name=QString("%1-%2%3.png").arg(QStringList{"zh","en","es"}[i],fileNames[j],compact?"-compact":"");
                    if(!snapshot.save(QDir(directory).filePath(name)))return false;
                    if(j==Saves) {
                        scroll->ensureWidgetVisible(sheet->findChild<QLineEdit*>("backupName"),0,40);
                        QApplication::processEvents();
                        if(!grab().save(QDir(directory).filePath("backups-"+name)))return false;
                    }
                }
            }
            controlTab=1;navigate(Controls);QApplication::processEvents();
            if(!motionUi.map || !motionUi.calibrate || motionUi.calibrate->toolTip().isEmpty())return false;
            for (auto* spin:sheet->findChildren<QDoubleSpinBox*>()) {
                auto* edit=spin->findChild<QLineEdit*>();
                if (!edit || edit->contentsRect().marginsRemoved(edit->textMargins()).width()
                        < edit->fontMetrics().horizontalAdvance(edit->text())+4) return false;
            }
            input={{"devices",QJsonArray{QJsonObject{{"id",1},{"name","Xbox 360 Controller"}}}},
                   {"selected",1},{"gyro",true},{"accel",true}};
            updateControls();
            const auto neutral=motionUi.map->grab().toImage();
            input["tiltAngle"]=35.;updateControls();
            const auto tilted=motionUi.map->grab().toImage();
            if (tilted==neutral) return false;
            // Positive yaw and pitch should move the dot into the upper-left quadrant.
            // The right stick reports the opposite convention for the same raw values.
            const QRect upperLeft(0,0,tilted.width()*3/8,tilted.height()/2);
            const QRect lowerRight=upperLeft.translated(tilted.width()-upperLeft.width(),
                                                        tilted.height()-upperLeft.height());
            input["x"]=.5;input["y"]=.5;updateControls();
            const auto gyro=motionUi.map->grab().toImage();
            if (gyro.copy(upperLeft)==tilted.copy(upperLeft) || gyro.copy(lowerRight)!=tilted.copy(lowerRight))
                return false;
            config["pointer"]=2;updateControls();
            const auto stick=motionUi.map->grab().toImage();
            if (stick.copy(lowerRight)==tilted.copy(lowerRight) || stick.copy(upperLeft)!=tilted.copy(upperLeft))
                return false;
            config["pointer"]=4;
            input["accel"]=false;input["gyro"]=false;input["activeTilt"]=2;input["activePointer"]=2;
            input["tiltAngle"]=0.;updateControls();
            const auto level=motionUi.map->grab().toImage();
            input["tiltAngle"]=-35.;updateControls();
            if (motionUi.map->grab().toImage()==level || motionUi.calibrate->isEnabled() ||
                !motionUi.message->text().contains("LT/RT")) return false;
            if(!directory.isEmpty()) {
                const auto name=QString("%1-motion%2.png").arg(QStringList{"zh","en","es"}[i],compact?"-compact":"");
                if (compact) scroll->ensureWidgetVisible(motionUi.message,0,25);
                QApplication::processEvents();
                if(!grab().save(QDir(directory).filePath(name)))return false;
            }
            input={};
            controlTab=0;
        }
    }
    return true;
}
} // namespace Yarn
