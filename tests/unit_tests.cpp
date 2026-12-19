#include "orderbook/order_book.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL at line " << __LINE__ << ": " #cond "\n"; \
            std::exit(1);                                               \
        }                                                               \
    } while (0)

namespace {

void test_limit_fifo_and_partial_rest() {
    ob::OrderBook book;
    std::vector<ob::Event> ev;

    book.new_order(1, ob::Side::Sell, ob::OrderType::Limit, 101, 5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 1);
    ev.clear();

    book.new_order(2, ob::Side::Sell, ob::OrderType::Limit, 101, 5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 2);
    ev.clear();

    // Matches order 1 completely (5) and order 2 partially (2), both at resting price 101.
    book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 102, 7, ev);
    CHECK(ev.size() == 3);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 3);
    CHECK(ev[1].type == ob::EventType::Trade && ev[1].id == 1 &&
          ev[1].taker_id == 3 && ev[1].price == 101 && ev[1].qty == 5);
    CHECK(ev[2].type == ob::EventType::Trade && ev[2].id == 2 &&
          ev[2].taker_id == 3 && ev[2].price == 101 && ev[2].qty == 2);
    ev.clear();

    // Incoming buy larger than remaining ask (3) should sweep order 2 and rest remainder (4) at 105.
    book.new_order(4, ob::Side::Buy, ob::OrderType::Limit, 105, 7, ev);
    CHECK(ev.size() == 2);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 4);
    CHECK(ev[1].type == ob::EventType::Trade && ev[1].id == 2 &&
          ev[1].taker_id == 4 && ev[1].price == 101 && ev[1].qty == 3);
    ev.clear();

    book.query(5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Bid && ev[0].price == 105 && ev[0].qty == 4);
}

void test_price_priority_and_multi_level() {
    ob::OrderBook book;
    std::vector<ob::Event> ev;

    book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 99, 4, ev);
    book.new_order(2, ob::Side::Buy, ob::OrderType::Limit, 101, 3, ev);
    book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
    ev.clear();

    // Sell at 100 should match 101 (3) first, then 100 (4), leaving 1 at 100 and 4 at 99.
    book.new_order(4, ob::Side::Sell, ob::OrderType::Limit, 100, 7, ev);
    CHECK(ev.size() == 3);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 4);
    CHECK(ev[1].type == ob::EventType::Trade && ev[1].id == 2 &&
          ev[1].taker_id == 4 && ev[1].price == 101 && ev[1].qty == 3);
    CHECK(ev[2].type == ob::EventType::Trade && ev[2].id == 3 &&
          ev[2].taker_id == 4 && ev[2].price == 100 && ev[2].qty == 4);
    ev.clear();

    book.query(5, ev);
    CHECK(ev.size() == 2);
    CHECK(ev[0].type == ob::EventType::Bid && ev[0].price == 100 && ev[0].qty == 1);
    CHECK(ev[1].type == ob::EventType::Bid && ev[1].price == 99 && ev[1].qty == 4);
}

void test_cancel_and_unknown() {
    ob::OrderBook book;
    std::vector<ob::Event> ev;

    book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
    book.new_order(2, ob::Side::Buy, ob::OrderType::Limit, 100, 6, ev);
    book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 7, ev);
    ev.clear();

    // Cancel middle order 2.
    book.cancel_order(2, ev);
    CHECK(ev.size() == 2);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 2);
    CHECK(ev[1].type == ob::EventType::Cancel && ev[1].id == 2 && ev[1].qty == 6);
    ev.clear();

    // Cancelling again should fail with Unknown.
    book.cancel_order(2, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 2 &&
          ev[0].reason == ob::RejectReason::Unknown);
    ev.clear();

    // Cancelling non-existent ID should fail with Unknown.
    book.cancel_order(999, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 999 &&
          ev[0].reason == ob::RejectReason::Unknown);
    ev.clear();

    // Remaining FIFO order should be 1 then 3, total qty 12.
    book.query(5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Bid && ev[0].price == 100 && ev[0].qty == 12);
    ev.clear();

    // Sell 8 at 100 should fill 1 (5) then 3 (3), leaving 3 with qty 4.
    book.new_order(4, ob::Side::Sell, ob::OrderType::Limit, 100, 8, ev);
    CHECK(ev.size() == 3);
    CHECK(ev[1].type == ob::EventType::Trade && ev[1].id == 1 && ev[1].qty == 5);
    CHECK(ev[2].type == ob::EventType::Trade && ev[2].id == 3 && ev[2].qty == 3);
    ev.clear();

    // Cancelling fully filled order 1 should fail with Unknown.
    book.cancel_order(1, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 1 &&
          ev[0].reason == ob::RejectReason::Unknown);
    ev.clear();

    // Cancel remaining order 3 (qty 4); level should disappear.
    book.cancel_order(3, ev);
    CHECK(ev.size() == 2);
    CHECK(ev[0].type == ob::EventType::Accept && ev[0].id == 3);
    CHECK(ev[1].type == ob::EventType::Cancel && ev[1].id == 3 && ev[1].qty == 4);
    ev.clear();

    book.query(5, ev);
    CHECK(ev.empty());
}

void test_rejects_duplicate_and_invalid() {
    ob::OrderBook book;
    std::vector<ob::Event> ev;

    // Invalid price (0 and negative) and invalid qty (0).
    book.new_order(1, ob::Side::Buy, ob::OrderType::Limit, 0, 5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 1 &&
          ev[0].reason == ob::RejectReason::Invalid);
    ev.clear();

    book.new_order(2, ob::Side::Sell, ob::OrderType::Limit, -10, 5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 2 &&
          ev[0].reason == ob::RejectReason::Invalid);
    ev.clear();

    book.new_order(3, ob::Side::Buy, ob::OrderType::Limit, 100, 0, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 3 &&
          ev[0].reason == ob::RejectReason::Invalid);
    ev.clear();

    // Valid order 10, then duplicate active ID 10.
    book.new_order(10, ob::Side::Buy, ob::OrderType::Limit, 100, 5, ev);
    CHECK(ev.size() == 1 && ev[0].type == ob::EventType::Accept);
    ev.clear();

    book.new_order(10, ob::Side::Sell, ob::OrderType::Limit, 105, 5, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 10 &&
          ev[0].reason == ob::RejectReason::Duplicate);
    ev.clear();

    // Cancel 10, then reuse ID 10 -> still Duplicate.
    book.cancel_order(10, ev);
    ev.clear();

    book.new_order(10, ob::Side::Buy, ob::OrderType::Limit, 100, 1, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 10 &&
          ev[0].reason == ob::RejectReason::Duplicate);
    ev.clear();

    // Fully fill order 11, then reuse ID 11 -> still Duplicate.
    book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 102, 4, ev);
    book.new_order(12, ob::Side::Buy, ob::OrderType::Limit, 102, 4, ev);
    ev.clear();

    book.new_order(11, ob::Side::Sell, ob::OrderType::Limit, 103, 2, ev);
    CHECK(ev.size() == 1);
    CHECK(ev[0].type == ob::EventType::Reject && ev[0].id == 11 &&
          ev[0].reason == ob::RejectReason::Duplicate);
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
    CHECK(ev[0].type == ob::EventType::Bid && ev[0].price == 100 && ev[0].qty == 7);
    CHECK(ev[1].type == ob::EventType::Bid && ev[1].price == 99 && ev[1].qty == 5);
    CHECK(ev[2].type == ob::EventType::Ask && ev[2].price == 101 && ev[2].qty == 3);
    CHECK(ev[3].type == ob::EventType::Ask && ev[3].price == 102 && ev[3].qty == 8);
    ev.clear();

    book.query(10, ev);
    CHECK(ev.size() == 6);
    CHECK(ev[2].type == ob::EventType::Bid && ev[2].price == 98 && ev[2].qty == 2);
    CHECK(ev[5].type == ob::EventType::Ask && ev[5].price == 103 && ev[5].qty == 6);
}

}  // namespace

int main() {
    test_limit_fifo_and_partial_rest();
    test_price_priority_and_multi_level();
    test_cancel_and_unknown();
    test_rejects_duplicate_and_invalid();
    test_query_depth_and_ordering();

    std::cout << "All Week 1 unit tests passed!\n";
    return 0;
}
