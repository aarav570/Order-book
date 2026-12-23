#include "orderbook/order_book.hpp"

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>

// Usage: ./orderbook <command_file>. Events go to stdout, diagnostics to stderr.
int main(int argc, char **argv)
{
    std::ios::sync_with_stdio(false);
    if (argc != 2)
    {
        std::cerr << "usage: ./orderbook <command_file>\n";
        return 2;
    }

    std::ifstream data(argv[1]);
    if (!data)
    {
        std::cerr << "Error: Could not open the input file\n";
        return 1;
    }
    ob::OrderBook book;
    std::vector<ob::Event> events;

    ob::OrderId id;
    ob::Side side;
    ob::OrderType type;
    ob::Price price;
    ob::Qty qty;
    std::size_t depth;

    auto reason_str = [](ob::RejectReason r)
    {
        switch (r)
        {
        case ob::RejectReason::Duplicate:
            return "DUPLICATE";
        case ob::RejectReason::Unknown:
            return "UNKNOWN";
        case ob::RejectReason::Invalid:
            return "INVALID";
        }
        return "INVALID";
    };

    std::string line;
    std::istringstream ss;
    while (getline(data, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        ss.clear();
        ss.str(line);
        std::string cmd, token;
        getline(ss, cmd, ',');
        if (cmd == "N")
        {
            getline(ss, token, ',');
            id = std::stoull(token);
            getline(ss, token, ',');
            if (token == "B")
                side = ob::Side::Buy;
            else if (token == "S")
                side = ob::Side::Sell;
            getline(ss, token, ',');
            if (token == "LIMIT")
                type = ob::OrderType::Limit;
            else if (token == "MARKET")
                type = ob::OrderType::Market;
            else if (token == "FOK")
                type = ob::OrderType::FOK;
            else
                type = ob::OrderType::IOC;
            getline(ss, token, ',');
            price = std::stoll(token);
            getline(ss, token, ',');
            if (token.front() == '-')
                qty = 0;
            else
                qty = std::stoull(token);
            book.new_order(id, side, type, price, qty, events);
        }
        else if (cmd == "C")
        {
            getline(ss, token, ',');
            id = std::stoull(token);
            book.cancel_order(id, events);
        }
        else if (cmd == "P")
        {
            getline(ss, token, ',');
            depth = std::stoull(token);
            book.query(depth, events);
        }
        else if (cmd == "M")
        {
            getline(ss, token, ',');
            id = std::stoull(token);
            getline(ss, token, ',');
            price = std::stoll(token);
            getline(ss, token, ',');
            if (token.front() == '-')
                qty = 0;
            else
                qty = std::stoull(token);
            book.modify_order(id, price, qty, events);
        }
        for (const ob::Event &ev : events)
        {
            switch (ev.type)
            {
            case ob::EventType::Accept:
                std::cout << "ACCEPT," << ev.id << '\n';
                break;
            case ob::EventType::Trade:
                std::cout << "TRADE," << ev.id << ',' << ev.taker_id
                          << ',' << ev.price << ',' << ev.qty << '\n';
                break;
            case ob::EventType::Cancel:
                std::cout << "CANCEL," << ev.id << ',' << ev.qty << '\n';
                break;
            case ob::EventType::Reject:
                std::cout << "REJECT," << ev.id << ',' << reason_str(ev.reason) << '\n';
                break;
            case ob::EventType::Bid:
                std::cout << "BID," << ev.price << ',' << ev.qty << '\n';
                break;
            case ob::EventType::Ask:
                std::cout << "ASK," << ev.price << ',' << ev.qty << '\n';
                break;
            }
        }
        events.clear();
    }
    return 0;
}
