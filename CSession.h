#pragma once
#include <boost/asio.hpp>
#include <boost/uuid/uuid_io.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <queue>
#include <mutex>
#include <memory>
#include "const.h"
#include "MsgNode.h"

using boost::asio::ip::tcp;
class CServer;


class CSession :public std::enable_shared_from_this<CSession>
{
public:
    CSession(boost::asio::io_context& io_context, CServer* server);
    ~CSession();
    tcp::socket& GetSocket();
    std::string& GetSessionId();
    void SetUserId(int uid);
    int GetUserId();
    void Start();
    void AsyncReadHead(int toatl_len);
    void AsyncReadBody(int total_len);
    void Close();
    void Send(char* msg, short max_length, short msgid);
    void Send(std::string msg, short msgid);

private:
    void AsyncReadFull(std::size_t maxLength, std::function<void(const boost::system::error_code&, std::size_t)> handler);
    void AsyncReadLen(std::size_t read_len, std::size_t total_len, std::function<void(const boost::system::error_code&, std::size_t)> handler);
    void HandleWrite(const boost::system::error_code& error, std::shared_ptr<CSession> shared_self);
    tcp::socket _socket;
    std::string _session_id;
    CServer* _server;
    char _data[MAX_LENGTH];
    bool _b_close;
    bool _b_head_parse;//头部是否解析完
    std::queue<shared_ptr<SendNode> > _send_que;//发送队列
    std::mutex _send_lock;
    //收到的头部结构
    std::shared_ptr<MsgNode> _recv_head_node;
    //收到的消息结构
    std::shared_ptr<RecvNode> _recv_msg_node;
    int user_uid;
};

class LogicNode {
    friend class LogicSystem;
public:
    LogicNode(shared_ptr<CSession>, shared_ptr<RecvNode>);
private:
    shared_ptr<CSession> _session;
    shared_ptr<RecvNode> _recvnode;
};

