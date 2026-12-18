// dictc – compile word lists into .tkd dictionaries.
//
//   dictc [--locale en_US] [--max-words 150000] [--min-freq 1] [--keep-offensive]
//         <input.combined|wordlist.txt> <output.tkd>
//   dictc --info <file.tkd>
//   dictc --lookup <file.tkd> <word>...

#include "engine/dictionary.h"
#include "engine/dictionarybuilder.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("dictc"));
    QTextStream out(stdout);
    QTextStream err(stderr);

    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Compile word lists into YumiBoard .tkd dictionaries"));
    p.addHelpOption();
    QCommandLineOption locale(QStringLiteral("locale"), QStringLiteral("Locale stored in the header."), QStringLiteral("locale"));
    QCommandLineOption maxWords(QStringLiteral("max-words"), QStringLiteral("Keep the N most frequent words."), QStringLiteral("n"), QStringLiteral("0"));
    QCommandLineOption minFreq(QStringLiteral("min-freq"), QStringLiteral("Drop words below this frequency (1-255)."), QStringLiteral("f"), QStringLiteral("1"));
    QCommandLineOption keepOffensive(QStringLiteral("keep-offensive"), QStringLiteral("Keep words marked possibly_offensive."));
    QCommandLineOption info(QStringLiteral("info"), QStringLiteral("Print information about a .tkd file."));
    QCommandLineOption lookup(QStringLiteral("lookup"), QStringLiteral("Look up words in a .tkd file."));
    p.addOptions({locale, maxWords, minFreq, keepOffensive, info, lookup});
    p.addPositionalArgument(QStringLiteral("input"), QStringLiteral("Word list (or .tkd with --info/--lookup)."));
    p.addPositionalArgument(QStringLiteral("output"), QStringLiteral("Output .tkd file."));
    p.process(app);
    const QStringList args = p.positionalArguments();

    if (p.isSet(info) || p.isSet(lookup)) {
        if (args.isEmpty())
            p.showHelp(1);
        Dictionary d;
        QString e;
        if (!d.open(args.first(), &e)) {
            err << "error: " << e << "\n";
            return 1;
        }
        if (p.isSet(info)) {
            out << "locale: " << d.locale() << "\nwords: " << d.wordCount() << "\nnodes: " << d.nodeCount() << "\n";
            return 0;
        }
        for (int i = 1; i < args.size(); ++i) {
            QString canonical;
            const int f = d.frequency(args[i], &canonical);
            out << args[i] << "\t" << f << "\t" << canonical << "\n";
        }
        return 0;
    }

    if (args.size() != 2)
        p.showHelp(1);
    DictionaryBuilder::Options o;
    o.maxWords = p.value(maxWords).toInt();
    o.minFrequency = p.value(minFreq).toInt();
    o.skipOffensive = !p.isSet(keepOffensive);
    DictionaryBuilder b(o);
    if (p.isSet(locale))
        b.setLocale(p.value(locale));

    QFile in(args[0]);
    if (!in.open(QIODevice::ReadOnly)) {
        err << "error: cannot open " << args[0] << ": " << in.errorString() << "\n";
        return 1;
    }
    QElapsedTimer t;
    t.start();
    QString e;
    b.parse(&in, &e);
    if (b.wordCount() == 0) {
        err << "error: no words read from " << args[0] << "\n";
        return 1;
    }
    if (!b.write(args[1], &e)) {
        err << "error: " << e << "\n";
        return 1;
    }
    Dictionary check;
    if (!check.open(args[1], &e)) {
        err << "error: written file does not load: " << e << "\n";
        return 1;
    }
    out << "wrote " << args[1] << ": " << check.wordCount() << " words, " << check.nodeCount()
        << " nodes, locale " << check.locale() << " (" << t.elapsed() << " ms)\n";
    return 0;
}
