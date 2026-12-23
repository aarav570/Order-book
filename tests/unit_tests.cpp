#include "orderbook/order_book.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL at line " << __LINE__ << ": " #cond "\n"; \
            std::exit(1);                                               \
        }                                                               \
    } while (0)

namespace {

bool is_accept(const ob::Event& e, ob::OrderId id) { return e.type == ob::EventType::Accept && e.id == id; }
bool is_reject(const ob::Event& e, ob::OrderId id, ob::RejectReason r) { return e.type == ob::EventType::Reject && e.id == id && e.reason == r; }
bool is_cancel(const ob::Event& e, ob::OrderId id, ob::Qty qty) { return e.type == ob::EventType::Cancel && e.id == id && e.qty == qty; }
bool is_trade(const ob::Event& e, ob::OrderId maker, ob::OrderId taker, ob::Price price, ob::Qty qty) {
      return e.type == ob::EventType::Trade && e.id == maker && e.taker_id == taker && e.price == price && e.qty == qty;
}
bool is_level(const ob::Event& e, ob::EventType t, ob::Price price, ob::Qty qty) { return e.type == t && e.price == price && e.qty == qty; }

void test_limit_fifo_and_partial_rest() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Sell, ob::OrderType::Limit, 101, 5, ev);
      CHECK(ev.size() == 1 && is_accept(ev[0], 1));
      ev.clear();

      book.new_order(2, ob::Side::Sell, ob::OrderType::Limit, 101, 5, ev);
      CHECK(ev.size() == 1 && is_accept(ev[0], 2));
      ev.clear();

      book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 102, 7, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 3) && is_trade(ev[1], 1, 3, 101, 5) && is_trade(ev[2], 2, 3, 101, 2));
      ev.clear();

      book.new_order(4, ob::Side::Buy, ob::OrderType::Limit, 105, 7, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 4) && is_trade(ev[1], 2, 4, 101, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 105, 4));
}

void test_price_priority_and_multi_level() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 99, 4, ev);
      book.new_order(2, ob::Side::Buy, ob::OrderType::Limit, 101, 3, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      ev.clear();

      book.new_order(4, ob::Side::Sell, ob::OrderType::Limit, 100, 7, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 4) && is_trade(ev[1], 2, 4, 101, 3) && is_trade(ev[2], 3, 4, 100, 4));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 2 && is_level(ev[0], ob::EventType::Bid, 100, 1) && is_level(ev[1], ob::EventType::Bid, 99, 4));
}

void test_cancel_and_unknown() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      book.new_order(2, ob::Side::Buy, ob::OrderType::Limit, 100, 6, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 7, ev);
      ev.clear();

      book.cancel_order(2, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 2) && is_cancel(ev[1], 2, 6));
      ev.clear();

      book.cancel_order(2, ev);
      book.cancel_order(999, ev);
      CHECK(ev.size() == 2 && is_reject(ev[0], 2, ob::RejectReason::Unknown) && is_reject(ev[1], 999, ob::RejectReason::Unknown));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 100, 12));
      ev.clear();

      book.new_order(4, ob::Side::Sell, ob::OrderType::Limit, 100, 8, ev);
      CHECK(ev.size() == 3 && is_trade(ev[1], 1, 4, 100, 5) && is_trade(ev[2], 3, 4, 100, 3));
      ev.clear();

      book.cancel_order(1, ev);
      CHECK(ev.size() == 1 && is_reject(ev[0], 1, ob::RejectReason::Unknown));
      ev.clear();

      book.cancel_order(3, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 3) && is_cancel(ev[1], 3, 4));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.empty());
}

void test_rejects_duplicate_and_invalid() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 0, 5, ev);
      book.new_order(2, ob::Side::Sell, ob::OrderType::Limit, -10, 5, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 0, ev);
      CHECK(ev.size() == 3);
      CHECK(is_reject(ev[0], 1, ob::RejectReason::Invalid));
      CHECK(is_reject(ev[1], 2, ob::RejectReason::Invalid));
      CHECK(is_reject(ev[2], 3, ob::RejectReason::Invalid));
      ev.clear();

      book.new_order(10, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      CHECK(ev.size() == 1 && is_accept(ev[0], 10));
      ev.clear();

      book.new_order(10, ob::Side::Sell, ob::OrderType::Limit, 105, 5, ev);
      CHECK(ev.size() == 1 && is_reject(ev[0], 10, ob::RejectReason::Duplicate));
      ev.clear();

      book.cancel_order(10, ev);
      ev.clear();
      book.new_order(10, ob::Side::Buy, ob::OrderType::Limit, 100, 1, ev);
      CHECK(ev.size() == 1 && is_reject(ev[0], 10, ob::RejectReason::Duplicate));
      ev.clear();

      book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 102, 4, ev);
      book.new_order(12, ob::Side::Buy, ob::OrderType::Limit, 102, 4, ev);
      ev.clear();
      book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 103, 2, ev);
      CHECK(ev.size() == 1 && is_reject(ev[0], 11, ob::RejectReason::Duplicate));
}

void test_query_depth_and_ordering() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 98, 2, ev);
      book.new_order(2, ob::Side::Buy, ob::OrderType::Limit, 100, 3, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 4, ev);
      book.new_order(4, ob::Side::Buy, ob::OrderType::Limit, 99, 5, ev);
      book.new_order(5, ob::Side::Sell, ob::OrderType::Limit, 103, 6, ev);
      book.new_order(6, ob::Side::Sell, ob::OrderType::Limit, 101, 1, ev);
      book.new_order(7, ob::Side::Sell, ob::OrderType::Limit, 101, 2, ev);
      book.new_order(8, ob::Side::Sell, ob::OrderType::Limit, 102, 8, ev);
      ev.clear();

      book.query(0, ev);
      CHECK(ev.empty());

      book.query(2, ev);
      CHECK(ev.size() == 4);
      CHECK(is_level(ev[0], ob::EventType::Bid, 100, 7));
      CHECK(is_level(ev[1], ob::EventType::Bid, 99, 5));
      CHECK(is_level(ev[2], ob::EventType::Ask, 101, 3));
      CHECK(is_level(ev[3], ob::EventType::Ask, 102, 8));
      ev.clear();

      book.query(10, ev);
      CHECK(ev.size() == 6);
      CHECK(is_level(ev[2], ob::EventType::Bid, 98, 2));
      CHECK(is_level(ev[5], ob::EventType::Ask, 103, 6));
}

void test_market_orders() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::Market, 100, 5, ev);
      book.new_order(2, ob::Side::Sell, ob::OrderType::Market, -1, 5, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::Market, 0, 0, ev);
      CHECK(ev.size() == 3 && is_reject(ev[0], 1, ob::RejectReason::Invalid) &&
            is_reject(ev[1], 2, ob::RejectReason::Invalid) && is_reject(ev[2], 3, ob::RejectReason::Invalid));
      ev.clear();

      book.new_order(1, ob::Side::Buy, ob::OrderType::Market, 0, 5, ev);
      book.new_order(4, ob::Side::Sell, ob::OrderType::Market, 0, 3, ev);
      CHECK(ev.size() == 4 && is_accept(ev[0], 1) && is_cancel(ev[1], 1, 5) &&
            is_accept(ev[2], 4) && is_cancel(ev[3], 4, 3));
      ev.clear();

      book.new_order(10, ob::Side::Sell, ob::OrderType::Limit, 101, 3, ev);
      book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 101, 2, ev);
      book.new_order(12, ob::Side::Sell, ob::OrderType::Limit, 103, 4, ev);
      ev.clear();

      book.new_order(13, ob::Side::Buy, ob::OrderType::Market, 0, 12, ev);
      CHECK(ev.size() == 5 && is_accept(ev[0], 13) && is_trade(ev[1], 10, 13, 101, 3) &&
            is_trade(ev[2], 11, 13, 101, 2) && is_trade(ev[3], 12, 13, 103, 4) && is_cancel(ev[4], 13, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.empty());

      book.new_order(20, ob::Side::Buy, ob::OrderType::Limit, 105, 4, ev);
      book.new_order(21, ob::Side::Buy, ob::OrderType::Limit, 104, 6, ev);
      ev.clear();

      book.new_order(22, ob::Side::Sell, ob::OrderType::Market, 0, 7, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 22) && is_trade(ev[1], 20, 22, 105, 4) && is_trade(ev[2], 21, 22, 104, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 104, 3));
      ev.clear();

      book.new_order(13, ob::Side::Buy, ob::OrderType::Limit, 100, 1, ev);
      book.new_order(22, ob::Side::Sell, ob::OrderType::Limit, 100, 1, ev);
      CHECK(ev.size() == 2 && is_reject(ev[0], 13, ob::RejectReason::Duplicate) && is_reject(ev[1], 22, ob::RejectReason::Duplicate));
}

void test_ioc_orders() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::IOC, 0, 5, ev);
      book.new_order(2, ob::Side::Sell, ob::OrderType::IOC, -5, 5, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::IOC, 100, 0, ev);
      CHECK(ev.size() == 3 && is_reject(ev[0], 1, ob::RejectReason::Invalid) &&
            is_reject(ev[1], 2, ob::RejectReason::Invalid) && is_reject(ev[2], 3, ob::RejectReason::Invalid));
      ev.clear();

      book.new_order(10, ob::Side::Sell, ob::OrderType::Limit, 100, 3, ev);
      book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 101, 4, ev);
      book.new_order(12, ob::Side::Sell, ob::OrderType::Limit, 102, 5, ev);
      ev.clear();

      book.new_order(13, ob::Side::Buy, ob::OrderType::IOC, 99, 5, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 13) && is_cancel(ev[1], 13, 5));
      ev.clear();

      book.new_order(14, ob::Side::Buy, ob::OrderType::IOC, 101, 10, ev);
      CHECK(ev.size() == 4 && is_accept(ev[0], 14) && is_trade(ev[1], 10, 14, 100, 3) &&
            is_trade(ev[2], 11, 14, 101, 4) && is_cancel(ev[3], 14, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Ask, 102, 5));
      ev.clear();

      book.new_order(15, ob::Side::Buy, ob::OrderType::IOC, 102, 3, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 15) && is_trade(ev[1], 12, 15, 102, 3));
      ev.clear();

      book.cancel_order(12, ev);
      ev.clear();

      book.new_order(20, ob::Side::Buy, ob::OrderType::Limit, 102, 3, ev);
      book.new_order(21, ob::Side::Buy, ob::OrderType::Limit, 101, 4, ev);
      book.new_order(22, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      ev.clear();

      book.new_order(23, ob::Side::Sell, ob::OrderType::IOC, 101, 10, ev);
      CHECK(ev.size() == 4 && is_accept(ev[0], 23) && is_trade(ev[1], 20, 23, 102, 3) &&
            is_trade(ev[2], 21, 23, 101, 4) && is_cancel(ev[3], 23, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 100, 5));
      ev.clear();

      book.new_order(14, ob::Side::Buy, ob::OrderType::Limit, 99, 1, ev);
      book.new_order(15, ob::Side::Buy, ob::OrderType::Limit, 99, 1, ev);
      CHECK(ev.size() == 2 && is_reject(ev[0], 14, ob::RejectReason::Duplicate) && is_reject(ev[1], 15, ob::RejectReason::Duplicate));
}

void test_fok_orders() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::FOK, 0, 5, ev);
      book.new_order(2, ob::Side::Sell, ob::OrderType::FOK, -1, 5, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::FOK, 100, 0, ev);
      CHECK(ev.size() == 3 && is_reject(ev[0], 1, ob::RejectReason::Invalid) &&
            is_reject(ev[1], 2, ob::RejectReason::Invalid) && is_reject(ev[2], 3, ob::RejectReason::Invalid));
      ev.clear();

      book.new_order(4, ob::Side::Buy, ob::OrderType::FOK, 100, 5, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 4) && is_cancel(ev[1], 4, 5));
      ev.clear();

      book.new_order(10, ob::Side::Sell, ob::OrderType::Limit, 100, 3, ev);
      book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 101, 2, ev);
      book.new_order(12, ob::Side::Sell, ob::OrderType::Limit, 102, 10, ev);
      ev.clear();

      book.new_order(13, ob::Side::Buy, ob::OrderType::FOK, 101, 6, ev);
      book.new_order(14, ob::Side::Buy, ob::OrderType::FOK, 105, 20, ev);
      CHECK(ev.size() == 4 && is_accept(ev[0], 13) && is_cancel(ev[1], 13, 6) &&
            is_accept(ev[2], 14) && is_cancel(ev[3], 14, 20));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 3 && is_level(ev[0], ob::EventType::Ask, 100, 3) &&
            is_level(ev[1], ob::EventType::Ask, 101, 2) && is_level(ev[2], ob::EventType::Ask, 102, 10));
      ev.clear();

      book.new_order(15, ob::Side::Sell, ob::OrderType::Limit, 101, 1, ev);
      ev.clear();

      book.new_order(16, ob::Side::Buy, ob::OrderType::FOK, 101, 6, ev);
      CHECK(ev.size() == 4 && is_accept(ev[0], 16) && is_trade(ev[1], 10, 16, 100, 3) &&
            is_trade(ev[2], 11, 16, 101, 2) && is_trade(ev[3], 15, 16, 101, 1));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Ask, 102, 10));
      ev.clear();

      book.new_order(13, ob::Side::Buy, ob::OrderType::Limit, 99, 1, ev);
      CHECK(ev.size() == 1 && is_reject(ev[0], 13, ob::RejectReason::Duplicate));
      ev.clear();

      book.cancel_order(12, ev);
      ev.clear();

      book.new_order(20, ob::Side::Buy, ob::OrderType::Limit, 102, 3, ev);
      book.new_order(21, ob::Side::Buy, ob::OrderType::Limit, 101, 5, ev);
      book.new_order(22, ob::Side::Buy, ob::OrderType::Limit, 100, 10, ev);
      ev.clear();

      book.new_order(23, ob::Side::Sell, ob::OrderType::FOK, 101, 9, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 23) && is_cancel(ev[1], 23, 9));
      ev.clear();

      book.new_order(24, ob::Side::Sell, ob::OrderType::FOK, 101, 6, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 24) && is_trade(ev[1], 20, 24, 102, 3) && is_trade(ev[2], 21, 24, 101, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 2 && is_level(ev[0], ob::EventType::Bid, 101, 2) && is_level(ev[1], ob::EventType::Bid, 100, 10));

      constexpr ob::Qty kMax = std::numeric_limits<ob::Qty>::max();
      ob::OrderBook max_book;
      ev.clear();
      max_book.new_order(1, ob::Side::Sell, ob::OrderType::Limit, 100, kMax - 10, ev);
      max_book.new_order(2, ob::Side::Sell, ob::OrderType::Limit, 101, 20, ev);
      ev.clear();
      max_book.new_order(3, ob::Side::Buy, ob::OrderType::FOK, 101, kMax - 5, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 3) && is_trade(ev[1], 1, 3, 100, kMax - 10) && is_trade(ev[2], 2, 3, 101, 5));
      ev.clear();
      max_book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Ask, 101, 15));

      max_book.new_order(4, ob::Side::Buy, ob::OrderType::Limit, 90, kMax - 10, ev);
      max_book.new_order(5, ob::Side::Buy, ob::OrderType::Limit, 89, 20, ev);
      ev.clear();
      max_book.new_order(6, ob::Side::Sell, ob::OrderType::FOK, 89, kMax - 5, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 6) && is_trade(ev[1], 4, 6, 90, kMax - 10) && is_trade(ev[2], 5, 6, 89, 5));
      ev.clear();
      max_book.query(5, ev);
      CHECK(ev.size() == 2 && is_level(ev[0], ob::EventType::Bid, 89, 15) && is_level(ev[1], ob::EventType::Ask, 101, 15));
}

void test_modify_orders() {
      ob::OrderBook book;
      std::vector<ob::Event> ev;

      book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      book.cancel_order(1, ev);
      book.new_order(2, ob::Side::Sell, ob::OrderType::Limit, 100, 5, ev);
      book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      book.new_order(4, ob::Side::Buy, ob::OrderType::Market, 0, 5, ev);
      ev.clear();

      book.modify_order(999, 100, 5, ev);
      book.modify_order(1, 100, 5, ev);
      book.modify_order(2, 100, 5, ev);
      book.modify_order(4, 100, 5, ev);
      CHECK(ev.size() == 4 && is_reject(ev[0], 999, ob::RejectReason::Unknown) &&
            is_reject(ev[1], 1, ob::RejectReason::Unknown) && is_reject(ev[2], 2, ob::RejectReason::Unknown) &&
            is_reject(ev[3], 4, ob::RejectReason::Unknown));
      ev.clear();

      book.new_order(10, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      book.new_order(11, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      ev.clear();

      book.modify_order(10, 0, 5, ev);
      book.modify_order(10, -5, 5, ev);
      book.modify_order(10, 100, 0, ev);
      CHECK(ev.size() == 3 && is_reject(ev[0], 10, ob::RejectReason::Invalid) &&
            is_reject(ev[1], 10, ob::RejectReason::Invalid) && is_reject(ev[2], 10, ob::RejectReason::Invalid));
      ev.clear();

      book.modify_order(10, 100, 5, ev);
      book.modify_order(10, 100, 3, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 10) && is_accept(ev[1], 10));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 100, 8));
      ev.clear();

      book.new_order(12, ob::Side::Sell, ob::OrderType::Limit, 100, 4, ev);
      CHECK(ev.size() == 3 && is_trade(ev[1], 10, 12, 100, 3) && is_trade(ev[2], 11, 12, 100, 1));
      ev.clear();

      book.new_order(13, ob::Side::Buy, ob::OrderType::Limit, 100, 6, ev);
      ev.clear();
      book.modify_order(11, 100, 5, ev);
      CHECK(ev.size() == 1 && is_accept(ev[0], 11));
      ev.clear();

      book.new_order(14, ob::Side::Sell, ob::OrderType::Limit, 100, 6, ev);
      CHECK(ev.size() == 2 && is_trade(ev[1], 13, 14, 100, 6));
      ev.clear();

      book.new_order(15, ob::Side::Buy, ob::OrderType::Limit, 99, 4, ev);
      ev.clear();
      book.modify_order(11, 99, 5, ev);
      CHECK(ev.size() == 1 && is_accept(ev[0], 11));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 99, 9));
      ev.clear();

      book.new_order(16, ob::Side::Sell, ob::OrderType::Limit, 99, 4, ev);
      CHECK(ev.size() == 2 && is_trade(ev[1], 15, 16, 99, 4));
      ev.clear();

      book.new_order(17, ob::Side::Sell, ob::OrderType::Limit, 101, 3, ev);
      ev.clear();
      book.modify_order(11, 102, 7, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 11) && is_trade(ev[1], 17, 11, 101, 3));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.size() == 1 && is_level(ev[0], ob::EventType::Bid, 102, 4));
      ev.clear();

      book.new_order(18, ob::Side::Buy, ob::OrderType::Limit, 100, 3, ev);
      book.new_order(19, ob::Side::Sell, ob::OrderType::Limit, 105, 7, ev);
      ev.clear();

      book.modify_order(19, 100, 7, ev);
      CHECK(ev.size() == 3 && is_accept(ev[0], 19) && is_trade(ev[1], 11, 19, 102, 4) && is_trade(ev[2], 18, 19, 100, 3));
      ev.clear();

      book.cancel_order(19, ev);
      CHECK(ev.size() == 1 && is_reject(ev[0], 19, ob::RejectReason::Unknown));
      ev.clear();

      book.new_order(20, ob::Side::Sell, ob::OrderType::Limit, 101, 5, ev);
      book.modify_order(20, 101, 3, ev);
      book.modify_order(20, 103, 4, ev);
      book.modify_order(20, 103, 6, ev);
      ev.clear();

      book.cancel_order(20, ev);
      CHECK(ev.size() == 2 && is_accept(ev[0], 20) && is_cancel(ev[1], 20, 6));
      ev.clear();

      book.query(5, ev);
      CHECK(ev.empty());

      book.new_order(21, ob::Side::Buy, ob::OrderType::Limit, 100, 10, ev);
      book.new_order(22, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
      book.new_order(23, ob::Side::Sell, ob::OrderType::Limit, 100, 6, ev);
      ev.clear();
      book.modify_order(21, 100, 5, ev);
      CHECK(ev.size() == 1 && is_accept(ev[0], 21));
      ev.clear();
      book.new_order(24, ob::Side::Sell, ob::OrderType::Limit, 100, 1, ev);
      CHECK(ev.size() == 2 && is_trade(ev[1], 22, 24, 100, 1));
}

}  // namespace

int main() {
      test_limit_fifo_and_partial_rest();
      test_price_priority_and_multi_level();
      test_cancel_and_unknown();
      test_rejects_duplicate_and_invalid();
      test_query_depth_and_ordering();
      test_market_orders();
      test_ioc_orders();
      test_fok_orders();
      test_modify_orders();

      std::cout << "All unit tests passed!\n";
      return 0;
}
