#include "orderbook/order_book.hpp"
namespace ob
{

    void OrderBook::execute_order(OrderId id, Side side, OrderType type, Price price, Qty qty, std::vector<Event> &out)
    {
        if (side == Side::Buy)
        {
            if (type == OrderType::FOK)
            {
                if (asks_.empty())
                {
                    out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
                    return;
                }
                Qty can_fill = 0;
                auto it = asks_.begin();
                while (can_fill < qty && it != asks_.end() && it->first <= price)
                {
                    if (it->second.total_qty >= qty - can_fill) {
                        can_fill = qty;
                        break;
                    }
                    can_fill += it->second.total_qty;
                    it = std::next(it);
                }
                if (can_fill < qty)
                {
                    out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
                    return;
                }
            }
            while (qty > 0)
            {
                if (!asks_.empty())
                {
                    auto it = asks_.begin();
                    Price best_price = it->first;
                    if (type != OrderType::Market && best_price > price)
                    {
                        break;
                    }
                    PriceLevel &level = it->second;
                    Order &maker = level.orders.front();
                    Qty fill = std::min(maker.qty, qty);
                    out.push_back(Event{.type = EventType::Trade, .id = maker.id, .taker_id = id, .price = best_price, .qty = fill});
                    maker.qty -= fill;
                    qty -= fill;
                    level.total_qty -= fill;
                    if (maker.qty == 0)
                    {
                        orders_.erase(maker.id);
                        level.orders.pop_front();
                    }
                    if (level.total_qty == 0)
                    {
                        asks_.erase(it);
                    }
                }
                else
                {
                    break;
                }
            }
            if (qty > 0 && type == OrderType::Limit)
            {
                PriceLevel &bidlevel = bids_[price];
                auto it = bidlevel.orders.insert(bidlevel.orders.end(), Order{id, qty, side});
                bidlevel.total_qty += qty;
                orders_[id] = OrderLoc{price, side, it};
            }
            if (qty > 0 && type == OrderType::Market)
            {
                out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
            }
            if (qty > 0 && type == OrderType::IOC)
            {
                out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
            }
        }
        else
        {
            if (type == OrderType::FOK)
            {
                if (bids_.empty())
                {
                    out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
                    return;
                }
                Qty can_fill = 0;
                auto it = bids_.begin();
                while (can_fill < qty && it != bids_.end() && it->first >= price)
                {
                    if (it->second.total_qty >= qty - can_fill) {
                        can_fill = qty;
                        break;
                    }
                    can_fill += it->second.total_qty;
                    it = std::next(it);
                }
                if (can_fill < qty)
                {
                    out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
                    return;
                }
            }
            while (qty > 0)
            {
                if (!bids_.empty())
                {
                    auto it = bids_.begin();
                    Price best_price = it->first;
                    if (type != OrderType::Market && best_price < price)
                    {
                        break;
                    }
                    PriceLevel &level = it->second;
                    Order &maker = level.orders.front();
                    Qty fill = std::min(maker.qty, qty);
                    out.push_back(Event{.type = EventType::Trade, .id = maker.id, .taker_id = id, .price = best_price, .qty = fill});
                    maker.qty -= fill;
                    qty -= fill;
                    level.total_qty -= fill;
                    if (maker.qty == 0)
                    {
                        orders_.erase(maker.id);
                        level.orders.pop_front();
                    }
                    if (level.total_qty == 0)
                    {
                        bids_.erase(it);
                    }
                }
                else
                {
                    break;
                }
            }
            if (qty > 0 && type == OrderType::Limit)
            {
                PriceLevel &asklevel = asks_[price];
                auto it = asklevel.orders.insert(asklevel.orders.end(), Order{id, qty, side});
                asklevel.total_qty += qty;
                orders_[id] = OrderLoc{price, side, it};
            }
            if (qty > 0 && type == OrderType::Market)
            {
                out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
            }
            if (qty > 0 && type == OrderType::IOC)
            {
                out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = qty});
            }
        }
    }

    void OrderBook::new_order(OrderId id, Side side, OrderType type, Price price, Qty qty, std::vector<Event> &out)
    {
        if (seen_ids_.find(id) != seen_ids_.end())
        {
            out.push_back(Event{EventType::Reject, id, 0, 0, 0, RejectReason::Duplicate});
            return;
        }
        if (price < 0 || (type != OrderType::Market && price <= 0) || qty == 0 || (type == OrderType::Market && price != 0))
        {
            out.push_back(Event{EventType::Reject, id, 0, 0, 0, RejectReason::Invalid});
            return;
        }
        seen_ids_.insert(id);
        out.push_back(Event{.type = EventType::Accept, .id = id});
        execute_order(id, side, type, price, qty, out);
    }

    void OrderBook::cancel_order(OrderId id, std::vector<Event> &out)
    {
        auto order_it = orders_.find(id);
        if (order_it == orders_.end())
        {
            out.push_back(Event{.type = EventType::Reject, .id = id, .reason = RejectReason::Unknown});
            return;
        }
        const OrderLoc loc = order_it->second;
        Qty rem_qty = loc.it->qty;
        Side side = loc.side;
        Price price = loc.price;
        out.push_back(Event{.type = EventType::Accept, .id = id});

        if (side == Side::Buy)
        {
            auto it = bids_.find(price);
            PriceLevel &level = it->second;
            level.total_qty -= rem_qty;
            level.orders.erase(loc.it);
            if (level.total_qty == 0)
            {
                bids_.erase(it);
            }
        }
        else
        {
            auto it = asks_.find(price);
            PriceLevel &level = it->second;
            level.total_qty -= rem_qty;
            level.orders.erase(loc.it);
            if (level.total_qty == 0)
            {
                asks_.erase(it);
            }
        }
        orders_.erase(order_it);
        out.push_back(Event{.type = EventType::Cancel, .id = id, .qty = rem_qty});
    }

    void OrderBook::query(std::size_t depth, std::vector<Event> &out) const
    {
        if (depth == 0)
        {
            return;
        }
        auto bid_it = bids_.begin();
        std::size_t cur = 0;
        while (cur < depth && bid_it != bids_.end())
        {
            out.push_back(Event{.type = EventType::Bid, .price = bid_it->first, .qty = bid_it->second.total_qty});
            bid_it = std::next(bid_it);
            cur++;
        }
        auto ask_it = asks_.begin();
        cur = 0;
        while (cur < depth && ask_it != asks_.end())
        {
            out.push_back(Event{.type = EventType::Ask, .price = ask_it->first, .qty = ask_it->second.total_qty});
            ask_it = std::next(ask_it);
            cur++;
        }
    }

    void OrderBook::modify_order(OrderId id, Price price, Qty qty, std::vector<Event> &out)
    {
        auto order_it = orders_.find(id);
        if (order_it == orders_.end())
        {
            out.push_back(Event{.type = EventType::Reject, .id = id, .reason = RejectReason::Unknown});
            return;
        }
        if (price <= 0 || qty == 0)
        {
            out.push_back(Event{.type = EventType::Reject, .id = id, .reason = RejectReason::Invalid});
            return;
        }
        out.push_back(Event{.type = EventType::Accept, .id = id});
        OrderLoc &loc = order_it->second;
        Side side = loc.side;
        Price old_price = loc.price;
        Qty old_qty = loc.it->qty;

        if (old_price == price && old_qty >= qty)
        {
            loc.it->qty = qty;
            if (side == Side::Buy)
            {
                PriceLevel &level = bids_[price];
                level.total_qty -= (old_qty - qty);
            }
            else
            {
                PriceLevel &level = asks_[price];
                level.total_qty -= (old_qty - qty);
            }
            return;
        }
        if (side == Side::Buy)
        {
            auto it = bids_.find(old_price);
            PriceLevel &level = it->second;
            level.total_qty -= old_qty;
            level.orders.erase(loc.it);
            if (level.total_qty == 0)
            {
                bids_.erase(it);
            }
        }
        else
        {
            auto it = asks_.find(old_price);
            PriceLevel &level = it->second;
            level.total_qty -= old_qty;
            level.orders.erase(loc.it);
            if (level.total_qty == 0)
            {
                asks_.erase(it);
            }
        }
        orders_.erase(order_it);
        execute_order(id, side, OrderType::Limit, price, qty, out);
    }

}