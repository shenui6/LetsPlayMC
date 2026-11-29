#pragma once
#include "servermanager.h"
#include "modscanner.h"
#include <QMainWindow>
#include <QMap>
#include "javadiscovery.h"
#include "serverquery.h"

class QStackedWidget; class QPushButton; class QComboBox; class QLineEdit;
class QSpinBox; class QCheckBox; class QLabel; class QProgressBar;
class QTreeWidget; class QPlainTextEdit; class QButtonGroup; class QVBoxLayout;
class QTimer;class QListWidget;
namespace Ui { class Surface; class Hero; }

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool offline = false, QWidget *parent = nullptr);
    void showPage(int page);
    void setDarkTheme(bool dark);
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    QWidget *homePage(); QWidget *createPage(); QWidget *modsPage();
    QWidget *consolePage(); QWidget *settingsPage(); QWidget *aboutPage();
    void rebuildServers(); void updateProfiles(); void updateCore();
    void refreshVersions(); void installServer();
    void scanMods(const QStringList &files); void renderMods(); void importMods();
    void chooseJava(QLineEdit *target); void openDirectory(const QString &path);
    void discoverJava(QLineEdit *target);
    void checkPort();void chooseIcon();void autoConfigure();
    ServerProfile formProfile()const;
    void editServer(const QString &id);void resetEditor();
    void pollServer();void displayStatus(const ServerStatus &);
    bool confirmCompatibility(const QString &file,const QString &warning,bool plugin);
    QString selectedConsoleId() const;
    void message(const QString &text, bool error = false);
    ServerProfile profile(const QString &id) const;

    ServerManager m_manager;
    bool m_dark=false, m_offline=false, m_scanning=false;
    bool m_importing=false,m_javaScanning=false;
    QString m_editId,m_iconSource,m_queryId;
    QList<JavaRuntime> m_runtimes;
    QTimer *m_portTimer=nullptr,*m_pollTimer=nullptr;
    ServerQuery *m_serverQuery=nullptr;
    QString m_core="fabric";
    QList<ModInfo> m_mods;
    QMap<QString,QStringList> m_logs;
    Ui::Surface *m_surface=nullptr;
    Ui::Hero *m_hero=nullptr;
    QWidget *m_titlebar=nullptr, *m_sidebar=nullptr, *m_serverContainer=nullptr;
    QVBoxLayout *m_serverLayout=nullptr;
    QStackedWidget *m_pages=nullptr;
    QButtonGroup *m_nav=nullptr, *m_cores=nullptr;
    QLabel *m_pageCaption=nullptr, *m_globalStatus=nullptr, *m_coreDescription=nullptr;
    QLabel *m_versionHint=nullptr, *m_progressLabel=nullptr, *m_modSummary=nullptr;
    QLabel *m_instanceCount=nullptr;
    QLabel *m_portStatus=nullptr,*m_logoPreview=nullptr,*m_autoAdvice=nullptr,*m_editBanner=nullptr,*m_customCoreInfo=nullptr;
    QLabel *m_liveMotd=nullptr,*m_liveIcon=nullptr,*m_liveState=nullptr,*m_playerSource=nullptr;
    QListWidget *m_onlinePlayers=nullptr;
    QComboBox *m_versions=nullptr, *m_modTarget=nullptr, *m_modFilter=nullptr, *m_consoleTarget=nullptr;
    QLineEdit *m_name=nullptr, *m_directory=nullptr, *m_java=nullptr, *m_motd=nullptr;
    QLineEdit *m_searchMods=nullptr, *m_command=nullptr, *m_defaultJava=nullptr;
    QLineEdit *m_customJar=nullptr;
    QSpinBox *m_memory=nullptr, *m_port=nullptr, *m_players=nullptr;
    QSpinBox *m_viewDistance=nullptr,*m_simulationDistance=nullptr;
    QCheckBox *m_eula=nullptr, *m_snapshots=nullptr;
    QCheckBox *m_onlineMode=nullptr;
    QPushButton *m_cancelEdit=nullptr,*m_saveEdit=nullptr;
    QPushButton *m_install=nullptr, *m_refresh=nullptr, *m_modImport=nullptr, *m_modAdd=nullptr;
    QPushButton *m_lightButton=nullptr, *m_darkButton=nullptr;
    QProgressBar *m_progress=nullptr;
    QTreeWidget *m_modTable=nullptr;
    QPlainTextEdit *m_console=nullptr;
};
