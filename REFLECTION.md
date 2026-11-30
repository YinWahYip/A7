# A7 reflection

Half a page, written after Stage 3.

## Which role in the pseudocode was hardest to map onto MyDB (T, C, A, getStats, allSubsets, "refers only to the left", ...), and what in the code base settled it?

The most difficult to wrap my head around was A, and keeping in mind how its attributes were used by the JOIN statements. The ExprTree was particularly helpful with my understanding in that regard. 

## Which of your breaking changes did none of your existing tests catch, and what did that tell you about your tests?

All mutations were caught, however when the right child's cost was excluded from the comparison it went completely undeteced.

## Where did your checkPlan and your optimizer disagree (the checker rejected a plan the optimizer produced, or accepted one you knew was wrong), and who was right?

The checker should accept a plan with the correct cost, regardless of whether it was optimized. However, there was only a disagreement when implementing a mutation. 

## Why is the set of tables enough as the memo table's key, even though the plan it returns carries predicates and a schema?  How did you convince yourself?

The set of table aliases determine the predicate and attributes, with constant predicates always following the smallest alias. I convinced myself of this by designing both memo and non memo plans to compare them.

## What did the AI get wrong, and how did you find out?

On ocassion, the AI would try to build actually build and compile the code. Although it did actually do that, explicit instructions needed to tell the AI that it will be all done on clear, not locally on our machines.
[check stage 2 and stage 3 logs]