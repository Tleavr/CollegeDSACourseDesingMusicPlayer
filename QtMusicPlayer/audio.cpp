#include "audio.h"
#include <QAudioOutput>
#include <QEventLoop>
#include <QMediaPlayer>
#include <QTimer>
#include <QUrl>

AudioPlayer::AudioPlayer(QObject* parent)
    : QObject(parent),
    player(new QMediaPlayer(this)),
    output(new QAudioOutput(this))
{
    player->setAudioOutput(output);
    output->setVolume(0.7f);

    connect(player, &QMediaPlayer::mediaStatusChanged, this,
        [this](QMediaPlayer::MediaStatus s) {
            if (s == QMediaPlayer::EndOfMedia) emit finished();
        });
    connect(player, &QMediaPlayer::positionChanged, this, &AudioPlayer::positionChanged);
    connect(player, &QMediaPlayer::durationChanged, this, &AudioPlayer::durationChanged);
    connect(player, &QMediaPlayer::metaDataChanged, this, &AudioPlayer::metaChanged);
}

void AudioPlayer::load(const QString& filePath, bool autoPlay)
{
    stop();
    player->setSource(QUrl::fromLocalFile(filePath));
    if (autoPlay) player->play();
    loaded = true;
}

void AudioPlayer::stop()
{
    player->stop();
    player->setSource(QUrl());
    loaded = false;
}

void AudioPlayer::togglePlayPause()
{
    if (!loaded) return;
    if (isPlaying()) player->pause();
    else             player->play();
}

void AudioPlayer::restart()
{
    if (loaded) player->setPosition(0);
}

void AudioPlayer::seekMs(qint64 ms)
{
    if (loaded) player->setPosition(ms);
}

void AudioPlayer::setVolume(int percent)
{
    output->setVolume(percent / 100.0f);
}

bool AudioPlayer::isLoaded() const { return loaded; }

bool AudioPlayer::isPlaying() const
{
    return player->playbackState() == QMediaPlayer::PlayingState;
}

qint64 AudioPlayer::positionMs() const { return player->position(); }
qint64 AudioPlayer::durationMs() const { return player->duration(); }

QMediaMetaData AudioPlayer::metaData() const
{
    return player->metaData();
}

// Qt loads media asynchronously, so we wait (briefly) for the duration and the metadata.
int AudioPlayer::probeInfo(const QString& filePath, QString& title, QString& artist)
{
    QMediaPlayer probe;
    QEventLoop loop;

    auto readMeta = [&] {
        QMediaMetaData md = probe.metaData();
        QString t = md.value(QMediaMetaData::Title).toString();
        QString a = md.value(QMediaMetaData::ContributingArtist).toString();
        if (a.isEmpty()) a = md.value(QMediaMetaData::AlbumArtist).toString();
        if (!t.isEmpty()) title = t;
        if (!a.isEmpty()) artist = a;
        };

    auto tryFinish = [&] {
        readMeta();
        bool ready = probe.mediaStatus() == QMediaPlayer::LoadedMedia
            || probe.mediaStatus() == QMediaPlayer::BufferedMedia;
        if (ready && probe.duration() > 0) loop.quit();
        };

    QObject::connect(&probe, &QMediaPlayer::metaDataChanged, &loop, tryFinish);
    QObject::connect(&probe, &QMediaPlayer::durationChanged, &loop, tryFinish);
    QObject::connect(&probe, &QMediaPlayer::mediaStatusChanged, &loop,
        [&](QMediaPlayer::MediaStatus s) {
            if (s == QMediaPlayer::InvalidMedia) loop.quit();
            else tryFinish();
        });
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);

    probe.setSource(QUrl::fromLocalFile(filePath));
    loop.exec();

    readMeta();
    return static_cast<int>((probe.duration() + 500) / 1000);
}