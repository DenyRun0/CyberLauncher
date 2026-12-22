#include "view.h"
#include <QClipboard>
#include <QTextCursor>
#include <QSpinBox>

using namespace extras;
using namespace desktopui;

void MainWindow::setupPreferences() {
    auto* d=desktop;
    d->memory=new QSlider(Qt::Horizontal);
    d->memory->setObjectName("defaultMemory");
    d->memory->setRange(ui->ramSpin->minimum(),ui->ramSpin->maximum());
    d->memory->setValue(ui->ramSpin->value());
    ui->ramSpin->hide();
    ui->cardRamLayout->insertWidget(1,d->ramValue=caption("amount"));
    ui->cardRamLayout->insertWidget(2,d->memory);
    connect(d->memory,&QSlider::valueChanged,ui->ramSpin,&QSpinBox::setValue);
    connect(ui->ramSpin,&QSpinBox::valueChanged,this,[d](int value){
        d->ramValue->setText(QString::number(value)+local(" ГБ"," GB"));
        d->memory->setValue(value);
    });
    d->archives=actionButton("openArchives",History);
    auto* paths=new QHBoxLayout;
    paths->addWidget(ui->openFolderButton);
    paths->addWidget(d->archives);
    ui->cardFilesLayout->addLayout(paths);
    connect(d->archives,&QPushButton::clicked,this,[this]{
        auto root=core::rootDir()/"backups";
        std::error_code ec;
        core::fs::create_directories(root,ec);
        if (!ec) openPath(root); else error(this,qs(ec.message()));
    });
    ui->logPreview->setAlignment(Qt::AlignTop|Qt::AlignLeft);
    ui->logPreview->setWordWrap(false);
    ui->cardRecentLayout->addStretch();
    auto* find=new QHBoxLayout;
    d->logFilter=new QLineEdit;
    d->logFilter->setClearButtonEnabled(true);
    d->logFilter->addAction(QIcon(glyph(Search,17)),QLineEdit::LeadingPosition);
    find->addWidget(d->logFilter,1);
    find->addWidget(d->logNext=actionButton("nextMatch",Arrow));
    find->addWidget(d->logCopy=actionButton("copyLog",News));
    find->addWidget(logsBtn);
    ui->pageLogLayout->insertLayout(1,find);
    auto search=[this,d] {
        auto* text=ui->logView;
        auto query=d->logFilter->text();
        if (query.isEmpty()) return;
        if (!text->find(query)) {
            text->moveCursor(QTextCursor::Start);
            text->find(query);
        }
    };
    connect(d->logNext,&QPushButton::clicked,this,search);
    connect(d->logFilter,&QLineEdit::returnPressed,this,search);
    connect(d->logCopy,&QPushButton::clicked,this,[this]{
        auto selected=ui->logView->textCursor().selectedText();
        QApplication::clipboard()->setText(selected.isEmpty()?ui->logView->toPlainText():selected.replace(QChar(0x2029),'\n'));
    });
    setupAppearance();
    auto* findKey=new QShortcut(QKeySequence::Find,this);
    connect(findKey,&QShortcut::activated,this,[this,d] {
        QLineEdit* field=nullptr;
        switch (ui->stack->currentIndex()) {
        case 1: field=onlineMods?ui->modSearchEdit:d->modFilter;break;
        case 2: selectCatalog(true,true);field=ui->packSearchEdit;break;
        case 4: field=d->logFilter;break;
        case 6: field=d->worldFilter;break;
        default: ui->navMods->click();selectCatalog(false,true);field=ui->modSearchEdit;
        }
        field->setFocus();
        field->selectAll();
    });
}

void MainWindow::translatePreferences() {
    auto* d=desktop;
    d->ramValue->setText(QString::number(ui->ramSpin->value())+local(" ГБ"," GB"));
    d->memory->setAccessibleName(ui->ramCaption->text());
    ui->ramHint->setText(local("Для збірок без власного ліміту.","Used unless the instance has its own limit."));
    d->archives->setText(local("Відкрити архіви","Open backups"));
    d->logFilter->setPlaceholderText(local("Пошук у журналі","Find in log"));
    d->logNext->setText(local("Далі","Next"));
    d->logCopy->setText(local("Копіювати","Copy"));
    d->logCopy->setToolTip(local("Копіювати виділення або весь журнал","Copy selection or the entire log"));
    d->navWorlds->setToolTip(local("Світи","Worlds"));
    d->worldFilter->setPlaceholderText(local("Назва папки світу","World folder name"));
    d->worldFolder->setText(local("Папка світів","Saves folder"));
    d->openWorld->setText(local("Відкрити папку","Open folder"));
    d->playWorld->setText(local("Грати у світі","Play world"));
    d->backupWorlds->setText(local("Копія світів","Back up worlds"));
}
