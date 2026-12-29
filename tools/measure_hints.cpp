// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

// Counts how many people a model finds in pictures with known people, and how often it is wrong. Next
// to each picture there has to be an XML file with boxes, as in the open sets HERIDAL and SARD.
//
// measure_hints <model.onnx> <folder> [use every n-th picture] [thorough]

#include "hints/person_finder.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QTextStream>
#include <QXmlStreamReader>

#include <algorithm>
#include <vector>

using namespace groundseen;

namespace {

struct Score {
    double least = 0; // only findings that are at least this sure
    int found = 0;
    int wrong = 0;
};

std::vector<PictureBox> peopleIn(const QString &path)
{
    std::vector<PictureBox> people;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return people;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (xml.name() == QLatin1String("bndbox"))
            people.emplace_back();
        else if (xml.name() == QLatin1String("xmin") && !people.empty())
            people.back().left = xml.readElementText().toDouble();
        else if (xml.name() == QLatin1String("ymin") && !people.empty())
            people.back().top = xml.readElementText().toDouble();
        else if (xml.name() == QLatin1String("xmax") && !people.empty())
            people.back().right = xml.readElementText().toDouble();
        else if (xml.name() == QLatin1String("ymax") && !people.empty())
            people.back().bottom = xml.readElementText().toDouble();
    }
    return people;
}

// The operator looks at the middle of a hint, so it has to be on the person or right next to it.
bool showsPerson(const PictureBox &hint, const PictureBox &person)
{
    constexpr double nextToPx = 15;
    const double x = (hint.left + hint.right) / 2;
    const double y = (hint.top + hint.bottom) / 2;
    return x >= person.left - nextToPx && x <= person.right + nextToPx && y >= person.top - nextToPx
        && y <= person.bottom + nextToPx;
}

void count(const std::vector<Finding> &findings, const std::vector<PictureBox> &people, Score &score)
{
    std::vector<bool> isFound(people.size());
    for (const Finding &finding : findings) {
        if (finding.confidence < score.least)
            continue;
        bool right = false;
        for (std::size_t i = 0; i < people.size(); ++i) {
            if (showsPerson(finding.box, people[i])) {
                right = true;
                isFound[i] = true;
            }
        }
        score.wrong += right ? 0 : 1;
    }
    score.found += int(std::ranges::count(isFound, true));
}

} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() < 3) {
        out << "measure_hints <model.onnx> <folder> [use every n-th picture] [thorough]\n";
        return 1;
    }
    PersonFinder finder(arguments[1].toStdWString(), 4);
    const QDir folder(arguments[2]);
    const int step = std::max(arguments.value(3, "1").toInt(), 1);
    const bool thorough = arguments.value(4) == QLatin1String("thorough");
    std::vector<Score> scores{{0.2}, {0.3}, {0.4}, {0.5}};
    int pictureCount = 0;
    int personCount = 0;
    QElapsedTimer timer;
    timer.start();
    const QStringList names = folder.entryList({"*.jpg", "*.png"}, QDir::Files);
    for (qsizetype i = 0; i < names.size(); i += step) {
        const QImage picture = QImage(folder.filePath(names[i])).convertToFormat(QImage::Format_RGB888);
        const std::vector<PictureBox> people =
            peopleIn(folder.filePath(QFileInfo(names[i]).completeBaseName() + ".xml"));
        const PictureData data{.rgb = picture.constBits(),
                               .widthPx = picture.width(),
                               .heightPx = picture.height(),
                               .bytesPerLine = picture.bytesPerLine()};
        std::vector<Finding> findings = finder.find(data);
        if (thorough) {
            for (const Finding &finding : finder.find(data, PersonFinder::PictureSize::Full))
                findings.push_back(finding);
            findings = withoutRepeats(std::move(findings));
        }
        for (Score &score : scores)
            count(findings, people, score);
        ++pictureCount;
        personCount += int(people.size());
    }
    if (!finder.errorText().empty() || pictureCount == 0 || personCount == 0) {
        out << "Nothing to count. " << QString::fromStdString(finder.errorText()) << '\n';
        return 1;
    }
    out << pictureCount << " pictures, " << personCount << " people, " << timer.elapsed() / pictureCount
        << " ms for a picture\n";
    for (const Score &score : scores) {
        out << "at least " << score.least << ": found " << score.found * 100 / personCount << "%, wrong "
            << QString::number(double(score.wrong) / pictureCount, 'f', 2) << " in a picture\n";
    }
    return 0;
}
