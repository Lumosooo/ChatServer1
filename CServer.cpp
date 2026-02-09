#include "CServer.h"
#include <iostream>
#include "AsioIOServicePool.h"
#include "UserMgr.h"

using namespace std;
using boost::asio::ip::tcp;

CServer::CServer(boost::asio::io_context& io_context, short port):
    _io_context(io_context),_port(port),_acceptor(io_context,tcp::endpoint(tcp::v4(),port))
{
    cout << "CServer start success, listen on port:" << _port << endl;
    StartAccept();
}

CServer::~CServer()
{
    cout << "CServer destruct listen on port:" << endl;
}

void CServer::ClearSession(std::string session_id)
{
    if (_sessions.find(session_id) != _sessions.end())
    {
        UserMgr::GetInstance()->RmvUserSession(_sessions[session_id]->GetUserId(),session_id);
    }

    {
        lock_guard<mutex> lock(_mutex);
        _sessions.erase(session_id);
    }
}

void CServer::HandlAccept(std::shared_ptr<CSession> new_session, const boost::system::error_code& error)
{
    if (!error)
    {
        new_session->Start();
        lock_guard<mutex> lock(_mutex);
        _sessions.insert(make_pair(new_session->GetSessionId(), new_session));
    }
    else {
        cout << "Session accept failed,error is " << error.what() << endl;
    }
    // 立即准备接受下一个连接
    StartAccept();
}

void CServer::StartAccept()
{
    auto& io_context = AsioIOServicePool::GetInstance()->GetIOService();
    shared_ptr<CSession> new_session = make_shared<CSession>(io_context, this);

    //此处换成lambda表达式
    _acceptor.async_accept(new_session->GetSocket(), [this, new_session](const boost::system::error_code& ec) {
        this->HandlAccept(new_session, ec);
        });
}



