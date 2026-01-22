#include "AsioIOServicePool.h"

AsioIOServicePool::~AsioIOServicePool()
{
    std::cout << "AsioIoServicePool destruct" << std::endl;
}

boost::asio::io_context& AsioIOServicePool::GetIOService()
{
    auto& ioservice = _ioServices[_nextIOService++];
    if (_nextIOService == _ioServices.size())
    {
        _nextIOService = 0;
    }
    return ioservice;
}

void AsioIOServicePool::Stop()
{
    for (auto& work : _works)
    {
        work->get_io_context().stop();
        work.reset();
    }

    for (auto& t : _threads)
    {
        t.join();// 主线程在这里阻塞，等待每个工作线程结束
    }
}

AsioIOServicePool::AsioIOServicePool(std::size_t size):
    _ioServices(size),_works(size),_nextIOService(0)
{
    for (int i = 0; i < size; ++i)
    {
        _works[i] = std::unique_ptr<Work>(new Work(_ioServices[i]));
    }
    //遍历多个ioservice，创建多个线程，每个线程内部启动ioservice
    for (int i = 0; i < _ioServices.size(); ++i)
    {
        _threads.emplace_back([this, i]() {
            this->_ioServices[i].run();
            });
    }
}


