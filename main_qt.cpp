#include <QApplication>
#include <QMainWindow>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QToolBar>
#include <QAction>
#include <QTimer>
#include <QInputDialog>
#include <QMessageBox>
#include "system_monitor.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(int refreshMs = 2000, int topN = 30) : timer(new QTimer(this)), topN(topN) {
        monitor = new SystemMonitor(refreshMs);
        table = new QTableWidget(this);
        table->setColumnCount(5);
        table->setHorizontalHeaderLabels({"PID","Name","CPU%","RSS(MB)","MEM%"});
        table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);

        auto *central = new QWidget(this);
        auto *lay = new QVBoxLayout(central);
        lay->addWidget(table);
        setCentralWidget(central);

        auto *tb = addToolBar("Actions");
        QAction *sortCpu = tb->addAction("Sort CPU");
        QAction *sortMem = tb->addAction("Sort Mem");
        QAction *killAct = tb->addAction("Kill PID");

        connect(sortCpu, &QAction::triggered, this, [this]{ monitor->sortByCpu(); refreshTable(); });
        connect(sortMem, &QAction::triggered, this, [this]{ monitor->sortByMemory(); refreshTable(); });
        connect(killAct, &QAction::triggered, this, &MainWindow::onKill);

        connect(timer, &QTimer::timeout, this, &MainWindow::onTimeout);
        timer->start(refreshMs);
        onTimeout();
    }

private slots:
    void onTimeout() {
        if (!monitor->update()) return;
        refreshTable();
    }

    void onKill() {
        bool ok = false;
        int pid = QInputDialog::getInt(this, "Kill process", "PID:", 0, 0, INT_MAX, 1, &ok);
        if (!ok) return;
        int ret = QMessageBox::question(this, "Confirm", QString("Kill PID %1?").arg(pid));
        if (ret != QMessageBox::Yes) return;
        bool k = monitor->killProcess((unsigned long)pid);
        QMessageBox::information(this, "Result", k ? "Process terminated" : "Failed to terminate process");
    }

    void refreshTable() {
        const auto &procs = monitor->getProcesses();
        table->setRowCount(std::min((int)procs.size(), topN));
        for (int i = 0; i < std::min((int)procs.size(), topN); ++i) {
            const auto &p = procs[i];
            table->setItem(i, 0, new QTableWidgetItem(QString::number(p.pid)));
            table->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(p.name)));
            table->setItem(i, 2, new QTableWidgetItem(QString::number(p.cpuPercent, 'f', 1)));
            double rssMB = (double)p.memBytes / 1024.0 / 1024.0;
            table->setItem(i, 3, new QTableWidgetItem(QString::number(rssMB, 'f', 1)));
            table->setItem(i, 4, new QTableWidgetItem(QString::number(p.memPercent, 'f', 1)));
        }
    }

private:
    SystemMonitor *monitor;
    QTableWidget *table;
    QTimer *timer;
    int topN;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    MainWindow w(2000, 30);
    w.resize(800,600);
    w.show();
    return app.exec();
}

#include "main_qt.moc"
