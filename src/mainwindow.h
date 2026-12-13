#pragma once
#include "servermanager.h"
#include "modscanner.h"
#include <QMainWindow>
#include <QMap>
#include <QProcess>
#include <QPointer>
#include "javadiscovery.h"
#include "serverquery.h"
#include "updater.h"
#include "marketplace.h"

class QParallelAnimationGroup; class QVariantAnimation; class QStackedWidget; class QPushButton; class QComboBox; class QLineEdit;
class QSpinBox; class QCheckBox; class QLabel; class QProgressBar; class QDialog;
class QTreeWidget; class QPlainTextEdit; class QButtonGroup; class QVBoxLayout;
class QTimer;class QListWidget;
class QTableWidget; class QLineEdit;
class QSystemTrayIcon;
namespace Ui { class Surface; class Hero; }

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool offline = false, QWidget *parent = nullptr);
    void showPage(int page);
    void setDarkTheme(bool dark);
    bool minimizeToTray();
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void changeEvent(QEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    QWidget *homePage(); QWidget *createPage(); QWidget *modsPage(); QWidget *downloadPage();
    QWidget *consolePage(); QWidget *settingsPage(); QWidget *aboutPage();
    QWidget *serverListPage(); QWidget *serverPropertiesPage(); QWidget *tunnelPage();
    void rebuildServers(); void updateProfiles(); void updateCore();
    void setThemeMode(const QString &mode, bool persist = true); void applyTheme(bool dark);
    void applyFont();
    bool isServerDetailPage(int page) const;
    void navigateBack();
    void positionToast();
    void stopComponentTransition();
    void animateComponents();
    void rebuildNavigation(); void filterServerList(); void openServerDetail(const QString &id); void probeNextServer();
    void refreshVersions(); void installServer(); void checkFrpProvider(); void openFrpPortal(bool login);
    void loadTunnelPage(); void refreshRemoteTunnels(); void selectTunnel(); void createRemoteTunnel();
    void refreshTunnelWarning(); void connectFrpAccount();
    bool confirmTunnelTarget(const QString &type, int port, const QString &host);
    void importTunnelConfig(); void restoreTunnelChoice();
    void frpRequest(const QString &provider, const QString &operation, const QJsonObject &payload, std::function<void(QJsonObject,QString)> done, int attempt = 1);
    void scanMods(const QStringList &files); void renderMods(); void importMods();
    void searchMarketplace(); void downloadMarketplaceItem(); bool installMarketplaceFile(const MarketplaceFile &file); void updateDownloadTarget(); void setDownloadType(const QString &type);
    void updateMarketplacePlatforms(); void refreshMarketplaceServers();
    QString marketplaceGameVersion() const; QStringList marketplaceLoaders() const;
    void setMarketplaceBusy(bool busy);
    void updateMarketplaceSources();
    void chooseJava(QComboBox *target); void openDirectory(const QString &path);
    void discoverJava();
    QString selectedJava() const;
    QLabel *m_javaScanHint=nullptr,*m_defaultJavaScanHint=nullptr;
    void checkPort();void chooseIcon();void autoConfigure();
    ServerProfile formProfile()const;
    void editServer(const QString &id);void resetEditor();
    void pollServer();void displayStatus(const ServerStatus &);
    bool confirmCompatibility(const QString &file,const QString &warning,bool plugin);
    QString selectedConsoleId() const;
    bool completeCommand(bool request=true);
    void refreshFrpcControls(); void toggleFrpc(); void appendFrpcLog(const QString &text);
    void message(const QString &text, bool error = false);
    ServerProfile profile(const QString &id) const;
    void startUpdateDownload(); void ensureUpdateProgressDialog();

    ServerManager m_manager;
    Marketplace m_marketplace;
    QString m_downloadType="mod";
    bool m_marketBusy=false;
    QString m_marketJobServer,m_marketJobVersion,m_marketJobType;
    QVector<MarketplaceItem> m_downloadItems;
    QHash<QString,QString> m_localTranslatedNames;
    QNetworkAccessManager *m_marketIcons=nullptr;
    bool m_dark=false, m_offline=false, m_scanning=false, m_loadingTunnel=false;
    bool m_importing=false,m_javaScanning=false;
    QString m_editId,m_iconSource,m_queryId;
    QList<JavaRuntime> m_runtimes;
    QTimer *m_portTimer=nullptr,*m_pollTimer=nullptr;
    ServerQuery *m_serverQuery=nullptr;
    QString m_core="fabric";
    QList<ModInfo> m_mods;
    QMap<QString,QStringList> m_logs;
    QMap<QString,QStringList> m_serverCommands;
    QString m_pendingCommandServer,m_pendingCommandText;
    QStringList m_commandMatches;
    qsizetype m_commandMatchIndex=0;
    Ui::Surface *m_surface=nullptr;
    Ui::Hero *m_hero=nullptr;
    QWidget *m_titlebar=nullptr, *m_sidebar=nullptr, *m_serverContainer=nullptr, *m_navContainer=nullptr;
    QSystemTrayIcon *m_tray=nullptr;
    QPushButton *m_navigationBack=nullptr;
    QLabel *m_toast=nullptr;
    QTimer *m_toastTimer=nullptr;
    QVBoxLayout *m_serverLayout=nullptr;
    QVBoxLayout *m_navLayout=nullptr;
    QStackedWidget *m_pages=nullptr;
    QButtonGroup *m_nav=nullptr, *m_cores=nullptr;
    QLabel *m_pageCaption=nullptr, *m_globalStatus=nullptr, *m_coreDescription=nullptr;
    QLabel *m_versionHint=nullptr, *m_progressLabel=nullptr, *m_modSummary=nullptr;
    QLabel *m_instanceCount=nullptr;
    QLabel *m_detailName=nullptr,*m_detailCore=nullptr,*m_detailStatus=nullptr;
    QLabel *m_portStatus=nullptr,*m_logoPreview=nullptr,*m_autoAdvice=nullptr,*m_editBanner=nullptr,*m_customCoreInfo=nullptr;
    QLabel *m_liveMotd=nullptr,*m_liveIcon=nullptr,*m_liveState=nullptr,*m_playerSource=nullptr;
    QListWidget *m_onlinePlayers=nullptr;
    QComboBox *m_versions=nullptr, *m_modTarget=nullptr, *m_modFilter=nullptr, *m_consoleTarget=nullptr;
    QComboBox *m_accentColor=nullptr;
    QLineEdit *m_name=nullptr, *m_directory=nullptr, *m_motd=nullptr;
    QLineEdit *m_searchMods=nullptr, *m_command=nullptr;
    QComboBox *m_java=nullptr,*m_defaultJava=nullptr;
    QLineEdit *m_marketQuery=nullptr,*m_curseForgeKey=nullptr;
    QString m_manualMarketVersion;
    QMap<QString,QString> m_manualMarketPlatform;
    QComboBox *m_marketSource=nullptr,*m_marketCategory=nullptr,*m_marketVersion=nullptr,*m_marketServer=nullptr,*m_marketLoader=nullptr,*m_marketSort=nullptr;
    QTreeWidget *m_marketResults=nullptr; QLabel *m_marketStatus=nullptr; QProgressBar *m_marketProgress=nullptr; QPushButton *m_marketDownload=nullptr,*m_marketPrev=nullptr,*m_marketNext=nullptr; int m_marketPage=0;
    QLineEdit *m_serverSearch=nullptr;
    QLineEdit *m_customJar=nullptr;
    QPushButton *m_uploadCore=nullptr;
    QString m_customGameVersion,m_customVersionHint;
    int m_coreScanSerial=0;
    QSpinBox *m_memory=nullptr, *m_port=nullptr, *m_players=nullptr;
    QSpinBox *m_viewDistance=nullptr,*m_simulationDistance=nullptr;
    QCheckBox *m_eula=nullptr, *m_snapshots=nullptr;
    QCheckBox *m_onlineMode=nullptr;
    QCheckBox *m_autoUpdates=nullptr,*m_devUpdates=nullptr;
    QComboBox *m_updateSource=nullptr;
    QPlainTextEdit *m_mirrorList=nullptr;
    QLabel *m_updateStatus=nullptr,*m_updateDialogStatus=nullptr;
    QDialog *m_updateDialog=nullptr; QProgressBar *m_updateDownloadProgress=nullptr; QPushButton *m_updateDialogClose=nullptr;
    bool m_updateApplying=false;
    Updater *m_updater=nullptr;
    QComboBox *m_frpProvider=nullptr,*m_tunnelProvider=nullptr;
    QLabel *m_frpStatus=nullptr,*m_tunnelStatus=nullptr,*m_tunnelWarning=nullptr,*m_tunnelDetails=nullptr;
    QComboBox *m_tunnelChoice=nullptr,*m_tunnelNode=nullptr;
    QWidget *m_tunnelCreate=nullptr;
    QPushButton *m_tunnelRefresh=nullptr,*m_tunnelLogin=nullptr,*m_tunnelCreateButton=nullptr,*m_frpConnect=nullptr,*m_frpDisconnect=nullptr,*m_tunnelImport=nullptr;
    QLineEdit *m_tunnelName=nullptr; QSpinBox *m_tunnelRemotePort=nullptr,*m_tunnelLocalPort=nullptr;
    QCheckBox *m_tunnelEncrypt=nullptr,*m_tunnelCompress=nullptr;
    QWidget *m_tunnelAdvanced=nullptr;
    QNetworkAccessManager *m_frpNet=nullptr;
    QHash<QString,QByteArray> m_frpAuth;
    QHash<QString,QJsonObject> m_frpAccount;
    QHash<QString,int> m_frpSessions;
    QSet<QString> m_frpConnecting;
    int m_tunnelRequest=0;
    QPushButton *m_downloadUpdate=nullptr;
    QPushButton *m_cancelEdit=nullptr,*m_saveEdit=nullptr;
    QPushButton *m_install=nullptr, *m_refresh=nullptr, *m_modImport=nullptr, *m_modAdd=nullptr;
    QPushButton *m_lightButton=nullptr, *m_darkButton=nullptr, *m_systemThemeButton=nullptr;
    QVariantAnimation *m_componentAnimation=nullptr;
    QList<QPointer<QWidget>> m_animatedWidgets;
    QString m_appliedAccent;
    QString m_themeModeValue="system", m_accentValue="#66b2ff";
    QProgressBar *m_progress=nullptr;
    QTreeWidget *m_modTable=nullptr;
    QTableWidget *m_serverTable=nullptr;
    QListWidget *m_coreFilters=nullptr;
    QString m_selectedServerId,m_serverCoreFilter="all",m_detailSection="properties",m_listProbeId; QStringList m_pendingListQueries;
    QMap<QString,int> m_playerCounts;
    QSet<QString> m_forcedDetailSections;
    QPlainTextEdit *m_console=nullptr, *m_frpcConsole=nullptr;
    QWidget *m_consoleLogArea=nullptr,*m_frpcLogPanel=nullptr;
    QVariantAnimation *m_frpcLogAnimation=nullptr;
    QPushButton *m_frpcToggle=nullptr, *m_frpcLogToggle=nullptr;
    QProcess *m_frpcProcess=nullptr;
    QMap<QString,QStringList> m_frpcLogs;
    QString m_frpcServerId; bool m_frpcLogExpanded=false;
    quint64 m_frpcRun=0;
    QLineEdit *m_frpcConfig=nullptr;
};
