#pragma once
#include <QDialog>
#include <QString>
#include <QUrl>
#include <memory>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTimer;
class QButtonGroup;

namespace campus {
class LocalSearchService;

// Unified Ctrl+K / top-bar local cache search dialog.
// Strictly read-only: queries only cached notices and resources inside the active schoolId.
// Dispatches exact selection via (kind, entityId) — never guesses by title.
class LocalSearchDialog final : public QDialog {
    Q_OBJECT
  public:
    enum class ResultKind { Notice, Resource };
    Q_ENUM(ResultKind)

    explicit LocalSearchDialog(const QString &schoolId, const QString &schoolName,
                               LocalSearchService *service = nullptr, QWidget *parent = nullptr);
    ~LocalSearchDialog() override;

    void setSearchService(LocalSearchService *service);
    void setSchool(const QString &schoolId, const QString &schoolName);
    void openWithQuery(const QString &initialQuery = {});
    void refreshResults();
    void invalidateCache();

  signals:
    void noticeRequested(QString noticeId);
    void resourceRequested(QString resourceId);
    void openUrlRequested(QUrl url);

  protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    struct ResultItem {
        ResultKind kind = ResultKind::Notice;
        QString schoolId;
        QString entityId;
        QString title;
        QString sourceOrProvider;
        QUrl url;
        QString dateText;
        QString matchedFieldsText;
        QString snippet;
        bool bodySearchable = false;
        bool favorite = false;
        QString badgeText;
    };

    void runSearch(int offset = 0, bool append = false);
    void updateSelectionActions();
    void activateCurrent();
    void openCurrentOriginal();
    void loadMore();
    void updateEmptyState(bool hasQuery, bool hasResults, const QString &message);

    struct SnapshotCache;
    std::unique_ptr<SnapshotCache> cache_;

    QString schoolId_;
    QString schoolName_;
    LocalSearchService *service_ = nullptr;
    quint64 generation_ = 0;
    int nextOffset_ = 0;
    bool hasMore_ = false;
    std::vector<ResultItem> items_;

    QLineEdit *queryInput_ = nullptr;
    QButtonGroup *scopeGroup_ = nullptr;
    QPushButton *scopeAll_ = nullptr;
    QPushButton *scopeNotices_ = nullptr;
    QPushButton *scopeResources_ = nullptr;
    QCheckBox *includeBody_ = nullptr;
    QComboBox *yearFilter_ = nullptr;
    QLabel *schoolBadge_ = nullptr;
    QLabel *summaryLabel_ = nullptr;
    QListWidget *resultsList_ = nullptr;
    QWidget *emptyState_ = nullptr;
    QLabel *emptyMessage_ = nullptr;
    QPushButton *loadMoreButton_ = nullptr;
    QPushButton *openButton_ = nullptr;
    QPushButton *openOriginalButton_ = nullptr;
    QPushButton *closeButton_ = nullptr;
    QTimer *debounceTimer_ = nullptr;
};
} // namespace campus
