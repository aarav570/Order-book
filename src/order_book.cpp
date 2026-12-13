#include "orderbook/order_book.hpp"
namespace ob{

void OrderBook::new_order(OrderId id,Side side,OrderType type,Price price,Qty qty,std::vector<Event>& out){
    if(seen_ids_.find(id)!=seen_ids_.end()){
        out.push_back(Event{EventType::Reject,id,0,0,0,RejectReason::Duplicate});
        return;
    }
    if(price<0 || (type!=OrderType::Market && price<=0) || qty==0) {
        out.push_back(Event{EventType::Reject,id,0,0,0,RejectReason::Invalid});
        return;
    }
    seen_ids_.insert(id);
    out.push_back(Event{.type=EventType::Accept, .id = id});
    if(side==Side::Buy){
        while(qty>0){
            if(!asks_.empty()){
                auto it = asks_.begin();
                Price best_price = it->first;
                if(best_price>price){break;}
                PriceLevel& level = it->second;
                Order& maker = level.orders.front();
                Qty fill = std::min(maker.qty,qty);
                out.push_back(Event{.type=EventType::Trade,.id = maker.id, .taker_id=id,.price = best_price, .qty = fill});
                maker.qty-=fill;
                qty-=fill;
                level.total_qty-=fill;
                if(maker.qty==0){
                    orders_.erase(maker.id);
                    level.orders.pop_front();
                }
                if(level.total_qty==0){
                    asks_.erase(it);
                }
            }
            else{break;}
        }
        if(qty>0 && type==OrderType::Limit){
            PriceLevel& bidlevel=bids_[price];
            auto it = bidlevel.orders.insert(bidlevel.orders.end(),Order{id,qty,side});
            bidlevel.total_qty+=qty;
            orders_[id]=OrderLoc{price,side,it};
        }
    }
    else {
        while (qty > 0) {
            if (!bids_.empty()) {
                auto it = bids_.begin();
                Price best_price = it->first;
                if (best_price < price) { break; }
                PriceLevel& level = it->second;
                Order& maker = level.orders.front();
                Qty fill = std::min(maker.qty, qty);
                out.push_back(Event{.type = EventType::Trade, .id = maker.id, .taker_id = id, .price = best_price, .qty = fill});
                maker.qty -= fill;
                qty -= fill;
                level.total_qty -= fill;
                if (maker.qty == 0) {
                    orders_.erase(maker.id);
                    level.orders.pop_front();
                }
                if (level.total_qty == 0) {
                    bids_.erase(it);
                }
            }
            else { break; }
        }
        if (qty > 0 && type == OrderType::Limit) {
            PriceLevel& asklevel = asks_[price];
            auto it = asklevel.orders.insert(asklevel.orders.end(), Order{id, qty, side});
            asklevel.total_qty += qty;
            orders_[id] = OrderLoc{price, side, it};
        }
    }
}
}