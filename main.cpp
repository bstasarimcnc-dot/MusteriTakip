#include <QApplication>
#include <QFile>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>

#include "mainwindow.h"

// Şifre, programın bulunduğu klasördeki sifre.txt dosyasının ilk satırıdır.
static bool checkPassword()
{
    const QString path = QApplication::applicationDirPath() + "/sifre.txt";

    if (!QFile::exists(path)) {
        QFile created(path);
        if (created.open(QIODevice::WriteOnly | QIODevice::Text)) {
            created.write("1234\n");
            created.close();
        }
        QMessageBox::information(nullptr, "Şifre Dosyası",
            "Şifre dosyası oluşturuldu:\n" + path +
            "\n\nVarsayılan şifre: 1234\n"
            "Şifrenizi değiştirmek için bu dosyayı Not Defteri ile açıp ilk satıra yeni "
            "şifrenizi yazın ve kaydedin.");
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::critical(nullptr, "Hata", "Şifre dosyası okunamadı:\n" + path);
        return false;
    }
    QString pass = QString::fromUtf8(f.readLine());
    pass.remove(QChar(0xFEFF)); // Not Defteri'nin eklediği olası BOM işareti
    pass = pass.trimmed();
    if (pass.isEmpty()) {
        QMessageBox::warning(nullptr, "Şifre Dosyası Boş",
            "sifre.txt dosyası boş. Dosyayı açıp ilk satıra şifrenizi yazın, kaydedin ve "
            "programı yeniden başlatın.");
        return false;
    }

    for (int i = 0; i < 3; ++i) {
        bool ok;
        QString input = QInputDialog::getText(nullptr, "Giriş", "Şifre:",
                                              QLineEdit::Password, "", &ok);
        if (!ok) return false;
        if (input == pass) return true;
        QMessageBox::warning(nullptr, "Hatalı Şifre",
                             QString("Şifre yanlış. Kalan hak: %1").arg(2 - i));
    }
    return false;
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (!checkPassword()) return 0;
    MainWindow w;
    w.show();
    return app.exec();
}
