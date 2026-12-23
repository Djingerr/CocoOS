#pragma once

#include <QList>
#include <QObject>
#include <QReadWriteLock>
#include <QSharedPointer>
#include <QString>
#include <QVector>

class NvAddress
{
public:
    NvAddress() = default;
    NvAddress(const QString& addr, uint16_t port) : m_addr(addr), m_port(port) {}
    QString address() const { return m_addr; }
    uint16_t port() const { return m_port; }
    bool isNull() const { return m_addr.isEmpty(); }
private:
    QString m_addr;
    uint16_t m_port = 0;
};

class NvComputer
{
public:
    QReadWriteLock lock;
    QString name;
    NvAddress activeAddress;
};

class ComputerManager : public QObject
{
    Q_OBJECT
public:
    explicit ComputerManager(QObject* parent = nullptr) : QObject(parent) {}
    QVector<QSharedPointer<NvComputer>> getComputers() { return m_computers; }
    QVector<QSharedPointer<NvComputer>> m_computers;
};
