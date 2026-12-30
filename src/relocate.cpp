// SPDX-License-Identifier: GPL-2.0-or-later
#include "relocate.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace {
const QString newName = QStringLiteral("Mirasono");
const QString oldName = QStringLiteral("Kijkluister");

bool isLink(const QString &path)
{
    const QFileInfo info(path);
    return info.isJunction() || info.isSymLink();
}

bool isRealDir(const QString &path)
{
    return !isLink(path) && QFileInfo(path).isDir();
}

#ifdef Q_OS_WIN
QString oldProgramDir()
{
    QString base = qEnvironmentVariable("ProgramW6432");
    if (base.isEmpty()) {
        base = qEnvironmentVariable("ProgramFiles");
    }
    return base.isEmpty() ? QString() : QDir::toNativeSeparators(base) + QLatin1Char('\\') + oldName;
}

// Snelkoppelingen van deze gebruiker die naar "from" wijzen, naar "to" laten wijzen (argumenten blijven staan)
void retargetShortcuts(const QString &from, const QString &to)
{
    const QString quick = qEnvironmentVariable("APPDATA") + QStringLiteral("/Microsoft/Internet Explorer/Quick Launch");
    const QString programs = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    const QStringList dirs{QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), programs,
                           programs + QStringLiteral("/Startup"), quick, quick + QStringLiteral("/User Pinned/TaskBar"),
                           quick + QStringLiteral("/User Pinned/StartMenu")};
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring target = to.toStdWString();
    const std::wstring folder = QDir::toNativeSeparators(QFileInfo(to).path()).toStdWString();
    for (const QString &dir : dirs) {
        const auto links = QDir(dir).entryInfoList({QStringLiteral("*.lnk")}, QDir::Files);
        for (const QFileInfo &file : links) {
            IShellLinkW *link = nullptr;
            if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void **>(&link)))) {
                return;
            }
            IPersistFile *store = nullptr;
            const std::wstring path = QDir::toNativeSeparators(file.absoluteFilePath()).toStdWString();
            if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&store)))) {
                wchar_t now[MAX_PATH] = {};
                if (SUCCEEDED(store->Load(path.c_str(), STGM_READWRITE))
                    && SUCCEEDED(link->GetPath(now, MAX_PATH, nullptr, SLGP_RAWPATH))
                    && QString::fromWCharArray(now).compare(from, Qt::CaseInsensitive) == 0) {
                    link->SetPath(target.c_str());
                    link->SetWorkingDirectory(folder.c_str());
                    wchar_t icon[MAX_PATH] = {};
                    int index = 0;
                    if (SUCCEEDED(link->GetIconLocation(icon, MAX_PATH, &index))
                        && QString::fromWCharArray(icon).compare(from, Qt::CaseInsensitive) == 0) {
                        link->SetIconLocation(target.c_str(), index);
                    }
                    const bool ok = SUCCEEDED(store->Save(nullptr, TRUE));
                    if (ok) {
                        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, path.c_str(), nullptr);
                    }
                    qInfo() << "Relocate: shortcut" << file.absoluteFilePath() << ok;
                }
                store->Release();
            }
            link->Release();
        }
    }
}

// "Starten met Windows" (registerwaarde): alleen het pad van de exe vervangen
void retargetAutostart(const QString &from, const QString &to)
{
    QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"), QSettings::NativeFormat);
    QString command = run.value(oldName).toString();
    if (command.contains(from, Qt::CaseInsensitive)) {
        run.setValue(oldName, command.replace(from, to, Qt::CaseInsensitive));
        qInfo() << "Relocate: autostart";
    }
}
#endif
}

QString Relocate::dataDir(const QString &base)
{
    const QString fresh = base + QLatin1Char('/') + newName;
    const QString settings = QStringLiteral("/settings.ini");
    // Oude mappen: Kijkluister (tot 4.36) en BigscreenHost (tot en met 3.8.1)
    for (const QString &name : {oldName, QStringLiteral("BigscreenHost")}) {
        const QString old = base + QLatin1Char('/') + name;
        if (!isRealDir(old)) {
            continue;
        }
        if (QDir(fresh).exists()) {
            if (QFile::exists(fresh + settings) || !QFile::exists(old + settings)) {
                break;   // al verhuisd
            }
            QDir().rmdir(fresh);   // alleen een lege map; anders blijft hij staan
            if (QDir(fresh).exists()) {
                return old;   // de instellingen staan nog in de oude map: niets kwijtraken
            }
        }
        // Een browser of speler van net kan de map nog even vasthouden
        bool moved = false;
        for (int i = 0; i < 8 && !moved; ++i) {
            if (i > 0) {
                QThread::msleep(250);
            }
            moved = QDir().rename(old, fresh);
        }
        if (!moved) {
            return old;   // blijft gewoon werken; volgende start opnieuw proberen
        }
        if (name == oldName) {
            linkOldDataDir(base);
        }
        break;
    }
    QDir().mkpath(fresh);
    return fresh;
}

bool Relocate::linkOldDataDir(const QString &base)
{
    const QString old = base + QLatin1Char('/') + oldName;
    const QString fresh = base + QLatin1Char('/') + newName;
    if (isLink(old)) {
        return true;
    }
    if (QFileInfo::exists(old) || !QDir(fresh).exists()) {
        return false;
    }
#ifdef Q_OS_WIN
    // Een koppeling (junction) mag zonder beheerdersrechten
    QProcess link;
    link.setProgram(QStringLiteral("cmd.exe"));
    link.setNativeArguments(QStringLiteral("/d /c mklink /J \"%1\" \"%2\"").arg(QDir::toNativeSeparators(old), QDir::toNativeSeparators(fresh)));
    link.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) { args->flags |= CREATE_NO_WINDOW; });
    link.start();
    link.waitForFinished(5000);
    if (!isLink(old)) {
        return false;
    }
    const std::wstring path = QDir::toNativeSeparators(old).toStdWString();
    SetFileAttributesW(path.c_str(), GetFileAttributesW(path.c_str()) | FILE_ATTRIBUTE_HIDDEN);
    return true;
#else
    return QFile::link(fresh, old);
#endif
}

bool Relocate::finish()
{
#ifdef Q_OS_WIN
    const QString old = oldProgramDir();
    const QString dir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
    // Alleen een geïnstalleerde versie (de installer zet het script ernaast), niet een losse bouw
    if (old.isEmpty() || dir.compare(old, Qt::CaseInsensitive) == 0 || !QFile::exists(dir + QStringLiteral("\\kijkluister-update.ps1"))) {
        return false;
    }
    const QString from = old + QStringLiteral("\\Kijkluister.exe");
    const QString to = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    retargetAutostart(from, to);
    if (!QDir(old).exists()) {
        return false;
    }
    retargetShortcuts(from, to);
    return true;
#else
    return false;
#endif
}

void Relocate::prepareRollback()
{
#ifdef Q_OS_WIN
    const QString old = oldProgramDir();
    if (old.isEmpty()) {
        return;
    }
    const QString from = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const QString to = old + QStringLiteral("\\Kijkluister.exe");
    retargetAutostart(from, to);
    retargetShortcuts(from, to);
#endif
}
