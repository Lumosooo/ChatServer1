#include "CSession.h"
#include "CServer.h"
#include <iostream>
#include <sstream>
#include <json/json.h>
#include <json/value.h>
#include <json/reader.h>
#include "LogicSystem.h"

CSession::CSession(boost::asio::io_context& io_context, CServer* server) :
    _socket(io_context), _server(server), _b_close(false), _b_head_parse(false)
{
    boost::uuids::uuid a_uuid = boost::uuids::random_generator()();
    _session_id = boost::uuids::to_string(a_uuid);
    _recv_head_node = std::make_shared<MsgNode>(HEAD_TOTAL_LEN);//头部长度为4 id+len
}

CSession::~CSession()
{
    std::cout << "CSession destruct" << std::endl;
}

tcp::socket& CSession::GetSocket()
{
    return _socket;
}

void CSession::SetUserId(int uid)
{
    user_uid = uid;
}

int CSession::GetUserId()
{
    return user_uid;
}

std::string& CSession::GetSessionId()
{
    return _session_id;
}

// 开始读取消息头
void CSession::Start()
{
    AsyncReadHead(HEAD_TOTAL_LEN);
}

//读取和解析消息头
void CSession::AsyncReadHead(int toatl_len)
{
    auto self = shared_from_this();
    //AsyncReadFull只有读完四个字节后 或 出现错误 才会执行回调函数
    AsyncReadFull(HEAD_TOTAL_LEN, [self, this](const boost::system::error_code& ec, std::size_t bytes_transfered)
        {
            try {
                // 错误处理：关闭连接并清理会话
                if (ec) {
                    std::cout << "handle read failed, error is " << ec.what() << endl;
                    Close();
                    _server->ClearSession(_session_id);
                    return;
                }

                // 长度不匹配：协议错误
                if (bytes_transfered < HEAD_TOTAL_LEN) {
                    std::cout << "read length not match, read [" << bytes_transfered << "] , total ["
                        << HEAD_TOTAL_LEN << "]" << endl;
                    Close();
                    _server->ClearSession(_session_id);
                    return;
                }

                _recv_head_node->Clear();// 清空之前的头部数据
                memcpy(_recv_head_node->_data, _data, bytes_transfered); //将_data中的前 bytes_transfered个字节复制到 _recv_head_node->_data中

                //获取头部ID数据
                short msg_id = 0;
                memcpy(&msg_id, _recv_head_node->_data, HEAD_ID_LEN);//将 _recv_head_node->_data 中的前2个字节复制到 msg_id 中
                //网络字节序转化为本地字节序  大端转小端
                msg_id = boost::asio::detail::socket_ops::network_to_host_short(msg_id);
                std::cout << "msg_id is " << msg_id << endl;

                //id非法
                //msg_id > MAX_LENGTH 比较存在问题？？？待修复
                if (msg_id > MAX_LENGTH) {
                    std::cout << "invalid msg_id is " << msg_id << endl;
                    _server->ClearSession(_session_id);
                    return;
                }
                short msg_len = 0;
                memcpy(&msg_len, _recv_head_node->_data + HEAD_ID_LEN, HEAD_DATA_LEN);
                //网络字节序转化为本地字节序
                msg_len = boost::asio::detail::socket_ops::network_to_host_short(msg_len);
                std::cout << "msg_len is " << msg_len << endl;

                //len非法
                if (msg_len > MAX_LENGTH) {
                    std::cout << "invalid data length is " << msg_len << endl;
                    _server->ClearSession(_session_id);
                    return;
                }

                _recv_msg_node = make_shared<RecvNode>(msg_len, msg_id);
                AsyncReadBody(msg_len);
            }
            catch (std::exception& e) {
                std::cout << "Exception code is " << e.what() << endl;
            }
        });
}

//读取完整长度
void CSession::AsyncReadFull(std::size_t maxLength, std::function<void(const boost::system::error_code&, std::size_t)> handler)
{
    //char _data[MAX_LENGTH] _data：目标内存地址
    //0：填充值（将每个字节设为0）
    //MAX_LENGTH：填充的字节数
    ::memset(_data, 0, MAX_LENGTH);// 清空缓冲区 
    AsyncReadLen(0, maxLength, handler);
}

//读取指定字节数
void CSession::AsyncReadLen(std::size_t read_len, std::size_t total_len,
    std::function<void(const boost::system::error_code&, std::size_t)> handler)
{
    auto self = shared_from_this();
    // boost::asio::buffer(数据指针, 数据长度)
    _socket.async_read_some(boost::asio::buffer(_data + read_len, total_len - read_len),
        [read_len, total_len, handler, self](const boost::system::error_code& ec, std::size_t  bytesTransfered) {
            // bytesTransfered  本次 async_read_some实际读取的字节数 总是 ≤ buffer 的大小
            if (ec) {
                // 出现错误，调用回调函数
                handler(ec, read_len + bytesTransfered);
                return;
            }

            if (read_len + bytesTransfered >= total_len) {
                //长度够了就调用回调函数
                handler(ec, read_len + bytesTransfered);
                return;
            }

            // 没有错误，且长度不足则继续读取
            self->AsyncReadLen(read_len + bytesTransfered, total_len, handler);
        });
}


void CSession::AsyncReadBody(int total_len)
{
    auto self = shared_from_this();
    AsyncReadFull(total_len,
        [self, this, total_len](const boost::system::error_code& ec, std::size_t bytes_transfered) {
            try {
                if (ec) {
                    std::cout << "handle read failed, error is " << ec.what() << endl;
                    Close();
                    _server->ClearSession(_session_id);
                    return;
                }

                if (bytes_transfered < total_len) {
                    std::cout << "read length not match, read [" << bytes_transfered << "] , total ["
                        << total_len << "]" << endl;
                    Close();
                    _server->ClearSession(_session_id);
                    return;
                }

                memcpy(_recv_msg_node->_data, _data, bytes_transfered);//bytes_transfered 大小为msg_len
                _recv_msg_node->_cur_len += bytes_transfered;
                _recv_msg_node->_data[_recv_msg_node->_total_len] = '\0';
                cout << "receive data is " << _recv_msg_node->_data << endl;
                //此处将消息投递到逻辑队列中
                LogicSystem::GetInstance()->PostMsgToQue(make_shared<LogicNode>(self, _recv_msg_node));

                //继续监听头部接受事件
                AsyncReadHead(HEAD_TOTAL_LEN);
            }
            catch (std::exception& e) {
                std::cout << "Exception code is " << e.what() << endl;
            }
        });
}

void CSession::Close() {
    _socket.close();
    _b_close = true;
}

//原始字符数组版本
void CSession::Send(char* msg, short max_length, short msg_id)
{
    std::lock_guard<std::mutex> lock(_send_lock);
    int send_que_size = _send_que.size();
    if (send_que_size > MAX_SENDQUE)
    {
        std::cout << "session:" << _session_id << "  send que fulled,size is " << MAX_SENDQUE << endl;
        return;
    }
    _send_que.push(make_shared<SendNode>(msg, max_length, msg_id));//创建发送节点并入队
    if (send_que_size > 0)//如果已有发送在进行，直接返回（消息已排队）
    {
        return;
    }

    //当队列为空
    auto& msgnode = _send_que.front();

    //此处换成lambda表达式
    auto self = shared_from_this();
    //将 buffer中的数据通过 socket 发送到网络对端
    boost::asio::async_write(_socket, boost::asio::buffer(msgnode->_data, msgnode->_total_len),
        [self](boost::system::error_code ec, std::size_t bytes_transferred) {
            self->HandleWrite(ec, self);
        });//异步写操作完成时调用lambda表达式
}

//std::string版本
void CSession::Send(std::string msg, short msgid) {
    std::lock_guard<std::mutex> lock(_send_lock);
    int send_que_size = _send_que.size();
    if (send_que_size > MAX_SENDQUE) {
        std::cout << "session: " << _session_id << " send que fulled, size is " << MAX_SENDQUE << endl;
        return;
    }

    _send_que.push(make_shared<SendNode>(msg.c_str(), msg.length(), msgid));
    if (send_que_size > 0) {
        return;
    }
    auto& msgnode = _send_que.front();
    //此处换成lambda表达式
    auto self = shared_from_this();
    boost::asio::async_write(_socket, boost::asio::buffer(msgnode->_data, msgnode->_total_len),
        [self](boost::system::error_code ec, std::size_t bytes_transferred) {
            self->HandleWrite(ec, self);
        });//异步写操作完成时调用lambda表达式
}

void CSession::HandleWrite(const boost::system::error_code& error, std::shared_ptr<CSession> shared_self) {
    //增加异常处理
    try {
        //无错
        if (!error) {
            std::lock_guard<std::mutex> lock(_send_lock);
            //cout << "send data " << _send_que.front()->_data+HEAD_LENGTH << endl;
            _send_que.pop();//弹出已发送的消息
            if (!_send_que.empty()) {//队列不为空
                auto& msgnode = _send_que.front();
                boost::asio::async_write(_socket, boost::asio::buffer(msgnode->_data, msgnode->_total_len),
                    std::bind(&CSession::HandleWrite, this, std::placeholders::_1, shared_self));
            }
        }
        else {
            std::cout << "handle write failed, error is " << error.what() << endl;
            Close();
            _server->ClearSession(_session_id);
        }
    }
    catch (std::exception& e) {
        std::cerr << "Exception code : " << e.what() << endl;
    }
}


LogicNode::LogicNode(shared_ptr<CSession> session, shared_ptr<RecvNode> recvnode) :
    _session(session), _recvnode(recvnode)
{

}