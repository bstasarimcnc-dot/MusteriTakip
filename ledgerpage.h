#pragma once
#include <QDateEdit>
#include <QLineEdit>
#include <QLocale>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QStyledItemDelegate>
#include <QWidget>

class QTableWidget;
class QLabel;
class QDoubleSpinBox;
class QPushButton;

// Türkçe sayı düzeni: binlik ayracı nokta, ondalık ayracı virgül (1.234.567,50)
inline QLocale trLocale() { return QLocale(QLocale::Turkish, QLocale::Turkey); }

// Para: 1234.5 -> "1.234,50"
inline QString formatMoney(double v) { return trLocale().toString(v, 'f', 2); }

// Miktar: gereksiz sıfırlar atılır. 1000 -> "1.000", 2.5 -> "2,5", 0.125 -> "0,125"
inline QString formatQty(double v)
{
    QString s = QString::number(v, 'f', 6);
    while (s.endsWith('0')) s.chop(1);
    if (s.endsWith('.')) s.chop(1);
    const int dot = s.indexOf('.');
    const int decimals = dot < 0 ? 0 : s.length() - dot - 1;
    return trLocale().toString(v, 'f', decimals);
}

// Girilen metni sayıya çevirir. Kabul edilen yazımlar:
//   "1.234,50" "1234,5" "1234.5" "12,5" "12.5" "1.000" (=1000) "1.234.567" (=1234567)
// Virgül varsa noktalar binlik ayracıdır. Virgül yoksa tek nokta, tam olarak 3 haneli bir
// gruptan önce geliyorsa binlik (1.000), aksi halde ondalık sayılır (12.5, 0.500).
inline double parseNumber(const QString &s)
{
    QString t = s.trimmed();
    t.remove(' ');
    if (t.isEmpty()) return 0.0;
    if (t.contains(',')) {
        t.remove('.');
        t.replace(',', '.');
    } else if (t.count('.') > 1) {
        t.remove('.');
    } else if (t.count('.') == 1 && !t.startsWith("0.")) {
        static const QRegularExpression grouped("^\\d{1,3}\\.\\d{3}$");
        if (grouped.match(t).hasMatch()) t.remove('.');
    }
    bool ok;
    double v = t.toDouble(&ok);
    return ok ? v : 0.0;
}

// Tarih hücrelerinde takvimli seçici açar
class DateDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override
    {
        auto *e = new QDateEdit(parent);
        e->setCalendarPopup(true);
        e->setDisplayFormat("dd.MM.yyyy");
        return e;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        QDate d = QDate::fromString(index.data(Qt::EditRole).toString(), "dd.MM.yyyy");
        if (!d.isValid()) d = QDate::currentDate();
        static_cast<QDateEdit *>(editor)->setDate(d);
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override
    {
        model->setData(index, static_cast<QDateEdit *>(editor)->date().toString("dd.MM.yyyy"));
    }
};

// Sadece rakam ve (nokta/virgül ile) ondalık kısım girilmesine izin verir
class NumberDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override
    {
        auto *e = new QLineEdit(parent);
        e->setValidator(new QRegularExpressionValidator(
            QRegularExpression("^[0-9.]*(,[0-9]*)?$"), e)); // rakam, nokta, tek virgül
        e->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return e;
    }
};

// Tek bir cari sayfası: iş kalemleri + alınan ödemeler + hesap özeti.
class LedgerPage : public QWidget
{
    Q_OBJECT
public:
    explicit LedgerPage(int ledgerId, const QString &title, bool closed, QWidget *parent = nullptr);

    int ledgerId() const { return m_id; }
    double remaining() const { return m_remaining; }
    void setReadOnly(bool ro);
    QString reportHtml(const QString &headerHtml) const; // PDF için

    QString title;
    bool closed = false;

signals:
    void balanceCleared();

private slots:
    void entryChanged(int row, int col);
    void payChanged(int row, int col);
    void deleteEntry();
    void deletePayment();
    void kdvChanged();
    void updateTotals();

private:
    void loadData();
    void appendEntryRow(int id, const QString &date, const QString &job, const QString &unit,
                        const QString &price, const QString &qty, const QString &desc,
                        int color = 0, bool skip = false);
    void appendPayRow(int id, const QString &date, const QString &amount, const QString &desc,
                      bool skip = false);
    void applySkipStyle(QTableWidget *t, int row, int lastCol, bool skip);
    void addColorButton(int row);
    void applyRowColor(int row, int colorIdx);

    int m_id;
    bool loading = false;
    double m_total = 0, m_remaining = 0;

    QLabel *banner;
    QTableWidget *table, *payTable;
    QPushButton *deleteEntryBtn, *deletePayBtn;
    QDoubleSpinBox *kdvRate;
    QLabel *totalLabel, *kdvLabel, *grandLabel, *paidLabel, *remainLabel;
};
