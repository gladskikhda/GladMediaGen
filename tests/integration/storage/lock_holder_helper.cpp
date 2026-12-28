#include <QCoreApplication>
#include <QFile>
#include <QLockFile>
#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
        return 2;

    QLockFile lock(QString::fromLocal8Bit(argv[1]));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(1000)) {
        std::fputs("BUSY\n", stdout);
        std::fflush(stdout);
        return 1;
    }

    std::fputs("LOCKED\n", stdout);
    std::fflush(stdout);

    // Hold lock until parent closes stdin or writes a byte.
    char ch = 0;
    while (std::fread(&ch, 1, 1, stdin) == 1) {
        if (ch == 'q')
            break;
    }

    lock.unlock();
    return 0;
}
