# Design note (due week 1)

## Data structures

The baseline matching engine (`ob::OrderBook`) separates order matching from input parsing and output formatting.   
Prices are represented as integer ticks (`int64_t`) and quantities as positive integers (`uint64_t`).

- **Bid book (`std::map<Price, PriceLevel, std::greater<Price>>`)**: Stores active buy price levels in descending order so `begin()` always contains the highest bid price.
- **Ask book (`std::map<Price, PriceLevel, std::less<Price>>`)**: Stores active sell price levels in ascending order so `begin()` always contains the lowest ask price.
- **Price level (`PriceLevel`)**: Holds a queue (`std::list<Order>`) of resting orders at that price so that between two orders at same price level, earlier order is given a higher priority, along with a cached `total_qty`. `std::list` provides stable iterators so an order can be cancelled from the middle of a queue in $O(1)$ without invalidating other iterators, and caching `total_qty` allows `P,depth` queries to read level totals without traversing the queue.
- **Active order lookup (`std::unordered_map<OrderId, OrderLoc>`)**: Maps each active resting `OrderId` to its side, price, and `std::list<Order>::iterator` for direct access during `Cancel` and `Modify`.
- **Used ID tracking (`std::unordered_set<OrderId>`)**: Records every accepted `OrderId` (including cancelled and fully filled orders) so reused IDs are rejected with `REJECT,id,DUPLICATE`.
- **Event output**: Engine operations emit structured `Event` records (`ACCEPT`, `TRADE`, `CANCEL`, `REJECT`, and `BID`/`ASK` depth entries) to the caller rather than writing to `stdout`.

## Complexity per operation

$P$ is the number of active price levels on a side.  
$K$ is the number of trades executed by an incoming order.  
$D$ is the requested depth in `P,depth`.

| Operation | Time complexity | Notes |
| :--- | :--- | :--- |
| **New non matching Limit** | $O(\log P)$ | Map lookup + $O(1)$ list push-back and hash insert |
| **New matching Limit** | $O(K + \log P)$ | $O(1)$ per fill at `begin()`, plus $O(\log P)$ if remainder rests |
| **Cancel** | Amortized $O(1)$  (worst case $O(\log P)$) |Lookup in unordered map + $O(1)$ `std::list::erase`. $O(\log P)$ only if Price level becomes empty. |
| **Query** | $O(D)$ | Walks up to `D` best levels per side using cached `total_qty` |

## Invariants & baseline trade-offs

- **Invariants**:   
-`best_bid < best_ask`  
-`(traded + cancelled + resting) = submitted` quantity  
-`ACCEPT,id` is emitted before any `TRADE` or `CANCEL` events for that command.
- **Trade-offs**: `std::map` performs heap allocations and `std::list` performs pointer chasing, which hurts cache locality under heavy load.  
This can be improved by using contiguous memory structures like vector even if it provides a worse theoretical Big-O Complexity.