#include "pef-manager.hpp"

#include <boost/asio/io_context.hpp>
#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/asio/connection.hpp>

int main()
{
    lg2::info("Phosphor IPMI PEF");

    boost::asio::io_context io;
    auto conn = std::make_shared<sdbusplus::asio::connection>(io);

    conn->request_name(PefServiceName);
    sdbusplus::asio::object_server objectServer(conn);
    PefManager mgr(conn, objectServer, std::string(PefRootObjectPath),
                   std::string(PefManagerInterfaceName));

    io.run();
    return 0;
}
