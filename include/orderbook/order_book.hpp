#pragma once

#include <cstddef>        
#include <cstdint>        
#include <functional>     
#include <list>           
#include <map>            
#include <unordered_map>  
#include <unordered_set>  
#include <vector>         
#include <algorithm>         

namespace ob {
using OrderId = std::uint64_t;
using Price = std::int64_t;
using Qty = std::uint64_t;
enum class Side {Buy, Sell};
enum class EventType {Accept,Trade,Cancel,Reject,Bid,Ask};
enum class OrderType {Limit,Market,IOC,FOK};
enum class RejectReason {Duplicate,Unknown,Invalid};

struct Event{
    EventType type;
    OrderId id = 0; //Accept, Trade, Cancel, Reject
    OrderId taker_id = 0; //Trade
    Price price = 0; //Trade, Bid, Ask
    Qty qty = 0; //Trade, Cancel, Bid, Ask
    RejectReason reason = RejectReason::Invalid; //Reject
};

// Design your own interface. Keep parsing and printing out of the engine.
class OrderBook {
public:
    void execute_order(OrderId id,Side side,OrderType type,Price price,Qty qty,std::vector<Event>& out);
    void new_order(OrderId id,Side side,OrderType type,Price price,Qty qty,std::vector<Event>& out);
    void cancel_order(OrderId id,std::vector<Event>& out);
    void modify_order(OrderId id, Price price, Qty qty, std::vector<Event>& out);
    void query(std::size_t depth, std::vector<Event>& out) const;

private:
    struct Order{
        OrderId id;
        Qty qty;
        Side side;
    };
    struct PriceLevel { 
        std::list<Order> orders;   
        Qty total_qty=0; 
    };
    struct OrderLoc { 
        Price price;
        Side side;
        std::list<Order>::iterator it;
    };
    std::map<Price,PriceLevel,std::greater<Price>> bids_;
    std::map<Price,PriceLevel,std::less<Price>> asks_;
    std::unordered_map<OrderId, OrderLoc> orders_;
    std::unordered_set<OrderId> seen_ids_;
};

}  // namespace ob
