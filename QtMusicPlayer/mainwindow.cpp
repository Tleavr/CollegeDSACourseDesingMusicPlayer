#include "mainwindow.h"

#include <QAbstractItemView>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QPushButton>
#include <QRectF>
#include <QSlider>
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrent>

// Shared time formatter for the whole program. Always uses the H:MM:SS format.
static QString fmtTime(qint64 seconds)
{
    return QString("%1:%2:%3").arg(seconds / 3600)
        .arg((seconds % 3600) / 60, 2, 10, QChar('0'))
        .arg(seconds % 60, 2, 10, QChar('0'));
}

// Remaining time of the current song (countdown), in H:MM:SS.
static QString remainingText(qint64 durMs, qint64 posMs)
{
    return fmtTime(qMax<qint64>(0, (durMs - posMs) / 1000));
}

// ---------- White icons drawn in code (no system icons) ----------
enum class IconKind { Prev, Play, Pause, Next, Stop };

static QIcon makeIcon(IconKind kind)
{
    const int s = 52;                       // Drawn large, shown at 34px (sharp on HiDPI screens)
    const double cx = s / 2.0, cy = s / 2.0;
    const double h = s * 0.46;              // Icon height
    const double w = s * 0.42;              // Triangle width

    QPixmap pm(s, s);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#FFFFFF"));

    auto triRight = [&](double x) {         // Right-pointing triangle, left edge at x
        QPolygonF tri;
        tri << QPointF(x, cy - h / 2) << QPointF(x, cy + h / 2) << QPointF(x + w, cy);
        p.drawPolygon(tri);
        };
    auto triLeft = [&](double x) {          // Left-pointing triangle, right edge at x
        QPolygonF tri;
        tri << QPointF(x, cy) << QPointF(x - w, cy - h / 2) << QPointF(x - w, cy + h / 2);
        p.drawPolygon(tri);
        };
    const double bar = s * 0.08;

    switch (kind) {
    case IconKind::Play:
        triRight(cx - w / 2 + s * 0.04);
        break;
    case IconKind::Pause:
        p.drawRoundedRect(QRectF(cx - s * 0.17, cy - h / 2, s * 0.12, h), 2, 2);
        p.drawRoundedRect(QRectF(cx + s * 0.05, cy - h / 2, s * 0.12, h), 2, 2);
        break;
    case IconKind::Next:                    // Triangle followed by a bar
        triRight(cx - w / 2 - s * 0.06);
        p.drawRect(QRectF(cx + w / 2 - s * 0.06, cy - h / 2, bar, h));
        break;
    case IconKind::Prev:                    // Bar followed by a triangle
        p.drawRect(QRectF(cx - w / 2 + s * 0.06 - bar, cy - h / 2, bar, h));
        triLeft(cx + w / 2 + s * 0.06);
        break;
    case IconKind::Stop:                    // Square
        p.drawRect(QRectF(cx - h * 0.4, cy - h * 0.4, h * 0.8, h * 0.8));
        break;
    }
    p.end();
    return QIcon(pm);
}

// Sets the play/pause icon based on the state we KNOW we just caused,
// not based on the player (Qt updates its state asynchronously).
static void setPlayIcon(QPushButton* btn, bool playing)
{
    btn->setIcon(makeIcon(playing ? IconKind::Pause : IconKind::Play));
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle("Song Playlist Queue Based");
    resize(900, 600);                       // Starting size only, the window is resizable
    setMinimumSize(720, 520);
    savePath = QDir(QCoreApplication::applicationDirPath()).filePath("playlist.txt");

    buildUi();

    connect(addBtn, &QPushButton::clicked, this, &MainWindow::onAdd);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClearQueue);
    connect(historyBtn, &QPushButton::clicked, this, &MainWindow::onHistory);
    connect(playBtn, &QPushButton::clicked, this, &MainWindow::onPlayPause);
    connect(prevBtn, &QPushButton::clicked, this, &MainWindow::onPrev);   // This is the STOP button
    connect(nextBtn, &QPushButton::clicked, this, &MainWindow::onNext);

    connect(&player, &AudioPlayer::finished, this, &MainWindow::onSongFinished);
    connect(&player, &AudioPlayer::positionChanged, this, &MainWindow::onPosition);
    connect(&player, &AudioPlayer::durationChanged, this, &MainWindow::onDuration);
    connect(&player, &AudioPlayer::metaChanged, this, &MainWindow::onMetaChanged);

    // Seek slider: while the user drags, we pause position updates and show the preview time
    connect(progress, &QSlider::sliderPressed, this, [this] { dragging = true; });
    connect(progress, &QSlider::sliderMoved, this, [this](int v) {
        timeLabel->setText(remainingText(player.durationMs(), v));
        });
    connect(progress, &QSlider::sliderReleased, this, [this] {
        dragging = false;
        player.seekMs(progress->value());
        });

    connect(volume, &QSlider::valueChanged, this, &MainWindow::onVolume);
    onVolume(volume->value());

    // Restore everything from the save file: queue, current song, and history
    playlist.loadFromFile(savePath.toStdString());
    if (playlist.hasCurrentSong()) {
        // Load the current song into the player without starting playback
        player.load(QString::fromStdString(playlist.getCurrentSong().filePath), false);
        setPlayIcon(playBtn, false);
    }
    refresh();
}

void MainWindow::buildUi()
{
    setStyleSheet(R"(
        QWidget#root { background: #2A2D34; }
        QFrame#card  { background: #32353D; border: 4px solid #9CA3C7; border-radius: 14px; }
        QLabel { color: #F2F2F2; background: transparent; }
        QLabel#stat { font-size: 18px; font-weight: bold; }
        QLabel#cover { background: #000000; border: 3px solid #9CA3C7; }
        QPushButton#text { background: transparent; color: #F2F2F2; border: none;
                           font-size: 20px; font-weight: bold; padding: 4px 8px; }
        QPushButton#text:hover { color: #9CA3C7; }
        QPushButton#ctrl { background: transparent; border: 4px solid #F2F2F2; border-radius: 28px;
                           min-width: 56px; max-width: 56px; min-height: 56px; max-height: 56px; }
        QPushButton#ctrl:hover { border-color: #9CA3C7; }
        QTableWidget { background: transparent; color: #F2F2F2; border: none;
                       gridline-color: transparent; font-size: 16px; }
        QTableWidget::item { padding: 6px; }
        QTableWidget::item:selected { background: #444A5C; color: #FFFFFF; }
        QHeaderView::section { background: transparent; color: #F2F2F2; border: none;
                               border-bottom: 4px solid #9CA3C7; font-size: 18px;
                               font-weight: bold; padding: 6px; }
        QSlider::groove:horizontal { height: 4px; background: #9CA3C7; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #F2F2F2; border-radius: 2px; }
        QSlider::handle:horizontal { background: #F2F2F2; width: 11px; height: 11px;
                                     margin: -4px 0; border-radius: 5px; }
    )");

    auto* root = new QWidget(this);
    root->setObjectName("root");
    setCentralWidget(root);

    auto* outer = new QVBoxLayout(root);
    outer->setContentsMargins(24, 20, 24, 20);
    outer->setSpacing(12);

    // ---------- Top bar ----------
    clearBtn = new QPushButton("Clear Queue  \u2715");
    clearBtn->setObjectName("text");
    historyBtn = new QPushButton("History");
    historyBtn->setObjectName("text");
    addBtn = new QPushButton("Add song  +");
    addBtn->setObjectName("text");

    // Same width for both side buttons so that History sits exactly in the center
    clearBtn->setMinimumWidth(240);
    addBtn->setMinimumWidth(240);

    auto* top = new QGridLayout;
    top->addWidget(clearBtn, 0, 0, Qt::AlignLeft);
    top->addWidget(historyBtn, 0, 1, Qt::AlignCenter);
    top->addWidget(addBtn, 0, 2, Qt::AlignRight);
    top->setColumnStretch(0, 1);
    top->setColumnStretch(1, 1);
    top->setColumnStretch(2, 1);

    // ---------- Playlist card ----------
    auto* listCard = new QFrame;
    listCard->setObjectName("card");
    auto* listLay = new QVBoxLayout(listCard);
    listLay->setContentsMargins(14, 10, 14, 10);

    table = new QTableWidget(0, 3);
    table->setHorizontalHeaderLabels({ "Song Name", "Artist", "Duration" });
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setShowGrid(false);
    table->setFocusPolicy(Qt::NoFocus);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    listLay->addWidget(table);

    // ---------- Totals under the card ----------
    totalSongsLabel = new QLabel;
    totalSongsLabel->setObjectName("stat");
    totalDurLabel = new QLabel;
    totalDurLabel->setObjectName("stat");

    auto* totals = new QHBoxLayout;
    totals->addWidget(totalSongsLabel);
    totals->addStretch();
    totals->addWidget(totalDurLabel);

    // ---------- Player card ----------
    const int kCover = 96;                  // Cover size (px)
    const int kSide = 190;                  // Width of the left and right boxes (px)

    // Counter font is smaller, and its width is measured from the text "0:00:00" itself
    QFont timeFont;
    timeFont.setPixelSize(28);
    timeFont.setBold(true);
    const int kInfo = QFontMetrics(timeFont).horizontalAdvance("0:00:00") + 8;

    auto* playerCard = new QFrame;
    playerCard->setObjectName("card");
    playerCard->setMinimumHeight(130);
    auto* pl = new QHBoxLayout(playerCard);
    pl->setContentsMargins(16, 12, 16, 12);
    pl->setSpacing(18);

    // ----- LEFT box: cover -----
    coverLabel = new QLabel;
    coverLabel->setObjectName("cover");
    coverLabel->setAlignment(Qt::AlignCenter);
    coverLabel->setFixedSize(kCover, kCover);

    auto* leftBox = new QWidget;
    leftBox->setFixedWidth(kSide);
    auto* leftLay = new QHBoxLayout(leftBox);
    leftLay->setContentsMargins(0, 0, 0, 0);
    leftLay->addWidget(coverLabel, 0, Qt::AlignLeft | Qt::AlignVCenter);

    // ----- MIDDLE: song name and artist above the progress bar, controls below -----
    nowTitle = new QLabel("Nothing playing");
    nowTitle->setAlignment(Qt::AlignCenter);
    nowTitle->setStyleSheet("font-size: 16px; font-weight: bold;");

    artistLabel = new QLabel;
    artistLabel->setAlignment(Qt::AlignCenter);
    artistLabel->setStyleSheet("font-size: 13px; color: #9CA3C7;");

    progress = new QSlider(Qt::Horizontal);
    progress->setRange(0, 0);

    prevBtn = new QPushButton;              // Acts as STOP: stops and rewinds to 0:00:00
    prevBtn->setObjectName("ctrl");
    prevBtn->setIcon(makeIcon(IconKind::Stop));
    prevBtn->setIconSize(QSize(34, 34));
    prevBtn->setToolTip("STOP PLAYBACK");

    playBtn = new QPushButton;
    playBtn->setObjectName("ctrl");
    playBtn->setIcon(makeIcon(IconKind::Play));
    playBtn->setIconSize(QSize(34, 34));

    nextBtn = new QPushButton;
    nextBtn->setObjectName("ctrl");
    nextBtn->setIcon(makeIcon(IconKind::Next));
    nextBtn->setIconSize(QSize(34, 34));

    auto* ctrls = new QHBoxLayout;
    ctrls->setSpacing(18);
    ctrls->addStretch();
    ctrls->addWidget(prevBtn);
    ctrls->addWidget(playBtn);
    ctrls->addWidget(nextBtn);
    ctrls->addStretch();

    auto* mid = new QVBoxLayout;
    mid->setSpacing(4);
    mid->addStretch();
    mid->addWidget(nowTitle);
    mid->addWidget(artistLabel);
    mid->addWidget(progress);
    mid->addLayout(ctrls);
    mid->addStretch();

    // ----- RIGHT box: volume bar, countdown, "Next:" caption, next song name -----
    volume = new QSlider(Qt::Horizontal);   // Bar only, no percentage text
    volume->setRange(0, 100);
    volume->setValue(70);
    volume->setFixedWidth(kCover);          // Same width as the cover image on the left

    // Hidden helper label: kept so onVolume() can update it safely, never shown
    volLabel = new QLabel("70%");
    volLabel->hide();

    timeLabel = new QLabel("0:00:00");      // Remaining time of the current song
    timeLabel->setFont(timeFont);
    timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    timeLabel->setFixedWidth(kInfo);

    auto* nextHead = new QLabel("Next:");   // Fixed caption
    nextHead->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    nextHead->setStyleSheet("font-size: 13px;");
    nextHead->setFixedWidth(kInfo);

    nextLabel = new QLabel("-");            // Next song name, elided in refresh()
    nextLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    nextLabel->setStyleSheet("font-size: 13px;");
    nextLabel->setFixedWidth(kInfo);

    auto* rightBox = new QWidget;
    rightBox->setFixedWidth(kSide);
    auto* info = new QVBoxLayout(rightBox);
    info->setContentsMargins(0, 0, 0, 0);
    info->setSpacing(2);
    info->addWidget(volume, 0, Qt::AlignRight);
    info->addWidget(timeLabel, 0, Qt::AlignRight);
    info->addWidget(nextHead, 0, Qt::AlignRight);
    info->addWidget(nextLabel, 0, Qt::AlignRight);
    info->addStretch();

    pl->addWidget(leftBox, 0, Qt::AlignVCenter);
    pl->addLayout(mid, 1);                  // Takes the middle space, so it stays centered
    pl->addWidget(rightBox, 0, Qt::AlignVCenter);

    // ---------- Assemble ----------
    outer->addLayout(top);
    outer->addWidget(listCard, 1);          // The list takes all the extra height
    outer->addLayout(totals);
    outer->addWidget(playerCard);
}

// ---------------- Cover art ----------------

void MainWindow::setCover(const QImage& img)
{
    if (img.isNull()) {                     // No picture: empty box, no text
        coverLabel->clear();
        return;
    }
    QPixmap pm = QPixmap::fromImage(img).scaled(88, 88,
        Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    pm = pm.copy((pm.width() - 88) / 2, (pm.height() - 88) / 2, 88, 88);   // Center crop
    coverLabel->setPixmap(pm);
}

void MainWindow::onMetaChanged()
{
    QMediaMetaData md = player.metaData();
    QImage img = md.value(QMediaMetaData::CoverArtImage).value<QImage>();
    if (img.isNull())
        img = md.value(QMediaMetaData::ThumbnailImage).value<QImage>();
    setCover(img);
    refresh();                              // Name and artist from metadata, once it arrives
}

// ---------------- Actions ----------------

void MainWindow::onAdd()
{
    // Multiple selection: hold Ctrl or Shift in the dialog
    QStringList paths = QFileDialog::getOpenFileNames(this, "Choose music files", QString(),
        "Audio Files (*.mp3 *.wav *.ogg);;All Files (*)");
    if (paths.isEmpty()) return;

    for (const QString& path : paths) {
        // Read the duration and tags on a background thread, so the window keeps responding.
        // The song is added to the queue later, in flushPendingAdds(), in the picked order.
        auto* watcher = new QFutureWatcher<Song>(this);
        connect(watcher, &QFutureWatcher<Song>::finished, this, &MainWindow::flushPendingAdds);
        pendingAdds.push_back(watcher);

        watcher->setFuture(QtConcurrent::run([path]() {
            QString title, artist;
            int dur = AudioPlayer::probeInfo(path, title, artist);

            Song s = MakeSongFromPath(path.toStdString(), dur);   // Fallback: name from the file name
            if (!title.isEmpty())  s.title = title.toStdString();
            if (!artist.isEmpty()) s.artist = artist.toStdString();
            return s;
            }));
    }
}

// Moves finished songs from the front of pendingAdds into the queue.
// We stop at the first unfinished one, so the queue keeps the order the files were picked.
void MainWindow::flushPendingAdds()
{
    bool added = false;
    while (!pendingAdds.empty() && pendingAdds.front()->isFinished()) {
        QFutureWatcher<Song>* watcher = pendingAdds.front();
        pendingAdds.pop_front();

        playlist.addSong(watcher->result());   // Enqueue, O(1)
        watcher->deleteLater();
        added = true;
    }
    if (added) refresh();
}

// Clear Queue: removes only the waiting songs. The playing song and the history stay.
void MainWindow::onClearQueue()
{
    playlist.clearQueue();
    refresh();
}

void MainWindow::onHistory()
{
    QDialog dlg(this);
    dlg.setWindowTitle("History");
    dlg.resize(420, 360);
    dlg.setStyleSheet(
        "QDialog { background: #2A2D34; }"
        "QListWidget { background: #32353D; color: #F2F2F2; border: none; font-size: 15px; }"
        "QPushButton { background: #444A5C; color: #F2F2F2; border: none; border-radius: 6px;"
        "              padding: 8px 18px; font-size: 15px; font-weight: bold; }"
        "QPushButton:disabled { background: #3A3D46; color: #888; }");

    auto* list = new QListWidget;
    auto* clearHistBtn = new QPushButton("Clear History");
    auto* popBtn = new QPushButton("Pop");

    // Shows the history top to bottom (most recently played song first), with durations.
    // The playing song is not in the history, so Pop moves the most recent finished song to the queue.
    auto fill = [&] {
        list->clear();
        const auto& items = playlist.getHistory().all();
        for (auto it = items.rbegin(); it != items.rend(); ++it) {
            QString line = QString::fromStdString(it->title + "  -  " + it->artist)
                + "   " + fmtTime(it->durationInSeconds);
            list->addItem(line);
        }
        clearHistBtn->setEnabled(!items.empty());
        popBtn->setEnabled(playlist.canPopHistory());
        };

    connect(clearHistBtn, &QPushButton::clicked, &dlg, [&] {
        playlist.clearHistory();            // Queue and playing song are not affected
        refresh();
        fill();
        });

    connect(popBtn, &QPushButton::clicked, &dlg, [&] {
        if (playlist.popHistory()) {        // Takes the most recent song back to the queue
            refresh();
            fill();
        }
        });

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(clearHistBtn);
    buttons->addStretch();
    buttons->addWidget(popBtn);

    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(list);
    lay->addLayout(buttons);

    fill();
    dlg.exec();
}

void MainWindow::onPlayPause()
{
    if (!player.isLoaded()) {               // Nothing loaded: start the next song
        if (!playlist.isEmpty()) playNext();
        return;
    }
    bool wasPlaying = player.isPlaying();
    player.togglePlayPause();
    setPlayIcon(playBtn, !wasPlaying);      // Icon follows what we just did
    refresh();
}

// The left button is STOP: pause and rewind the current song to 0:00:00.
void MainWindow::onPrev()
{
    if (!player.isLoaded()) return;
    player.restart();                       // Position back to 0
    if (player.isPlaying())
        player.togglePlayPause();           // Pause at the start
    setPlayIcon(playBtn, false);
    refresh();
}

void MainWindow::onNext()
{
    playNext();
}

void MainWindow::onSongFinished()
{
    playNext();                             // Auto-advance to the next song
}

void MainWindow::playNext()
{
    if (playlist.nextSong()) {              // Dequeue + push to history, O(1)
        setCover(QImage());                 // Clear the old cover before the new song loads
        player.load(QString::fromStdString(playlist.getCurrentSong().filePath));
        setPlayIcon(playBtn, true);         // load() starts playing right away
    }
    else {
        player.stop();
        setPlayIcon(playBtn, false);
    }
    refresh();
}

// ---------------- Live updates ----------------

void MainWindow::onPosition(qint64 ms)
{
    if (!dragging) progress->setValue(static_cast<int>(ms));
    timeLabel->setText(remainingText(player.durationMs(), ms));   // Countdown
}

void MainWindow::onDuration(qint64 ms)
{
    progress->setRange(0, static_cast<int>(ms));
    timeLabel->setText(remainingText(ms, player.positionMs()));   // Update as soon as the duration is known
}

void MainWindow::onVolume(int v)
{
    player.setVolume(v);
    volLabel->setText(QString("%1%").arg(v));   // Hidden, kept for consistency
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    playlist.saveToFile(savePath.toStdString());
    player.stop();
    QMainWindow::closeEvent(e);
}

// ---------------- Refresh the whole UI from the Playlist ----------------

void MainWindow::refresh()
{
    // Current song: name and artist from metadata. If metadata is missing, fall back to saved values.
    const bool hasCur = playlist.hasCurrentSong();
    QString curTitle = "Nothing playing";
    QString curArtist;
    qint64 curDuration = 0;

    if (hasCur) {
        Song c = playlist.getCurrentSong();
        curTitle = QString::fromStdString(c.title);
        curArtist = QString::fromStdString(c.artist);
        curDuration = c.durationInSeconds;

        if (player.isLoaded()) {
            QMediaMetaData md = player.metaData();
            QString mt = md.value(QMediaMetaData::Title).toString();
            QString ma = md.value(QMediaMetaData::ContributingArtist).toString();
            if (ma.isEmpty()) ma = md.value(QMediaMetaData::AlbumArtist).toString();
            if (!mt.isEmpty()) curTitle = mt;
            if (!ma.isEmpty()) curArtist = ma;
        }
    }

    nowTitle->setText(curTitle);
    artistLabel->setText(curArtist);

    // Table: first the playing song (highlighted, not counted), then the waiting queue
    table->setRowCount(0);

    auto addRow = [this](const QString& name, const QString& artist, qint64 secs, bool playing) {
        int row = table->rowCount();
        table->insertRow(row);

        auto* nameItem = new QTableWidgetItem(playing ? QString("\u25B6  ") + name : name);
        auto* artistItem = new QTableWidgetItem(artist);
        auto* durItem = new QTableWidgetItem(fmtTime(secs));

        for (auto* item : { nameItem, artistItem, durItem }) {
            item->setTextAlignment(Qt::AlignCenter);
            if (playing) {
                item->setBackground(QColor("#444A5C"));
                item->setForeground(QColor("#9CA3C7"));
                item->setFlags(Qt::ItemIsEnabled);     // Not selectable, not editable
            }
        }

        table->setItem(row, 0, nameItem);
        table->setItem(row, 1, artistItem);
        table->setItem(row, 2, durItem);
        };

    if (hasCur) addRow(curTitle, curArtist, curDuration, true);

    for (const Song& s : playlist.getAllQueueSongs())
        addRow(QString::fromStdString(s.title), QString::fromStdString(s.artist),
            s.durationInSeconds, false);

    // Totals: only the waiting queue (the playing song is excluded)
    totalSongsLabel->setText("Total Queue : " + QString::number(qulonglong(playlist.getTotalQueueSongs())));
    totalDurLabel->setText("Queue Duration : " + fmtTime(playlist.getTotalQueueDuration()));

    // Next song: shortened with "..." so it never gets wider than the right column
    QString nextName = playlist.hasNextSong()
        ? QString::fromStdString(playlist.peekNextSong().title)
        : QString("-");
    QFontMetrics fm(nextLabel->font());
    nextLabel->setText(fm.elidedText(nextName, Qt::ElideRight, nextLabel->width()));
    nextLabel->setToolTip(nextName);        // Full name on hover

    if (!player.isLoaded()) {
        timeLabel->setText("0:00:00");
        progress->setRange(0, 0);
        setCover(QImage());
    }
}