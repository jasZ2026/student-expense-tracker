# SCU Student Budget MVP

A native Qt Widgets and C++ walking skeleton for CSCI 187, built on the [course project template](https://github.com/jadekandel/CSCI-187-Template). Students can enter a budget amount, date range, and spending category, log expenses with a date, then view total budget, total spending, remaining budget, and a list of expenses.

## Requirements covered

- Set an initial amount, start date, end date, and category for each budget. To edit a budget, select it: the form fills with its saved values, and **Update budget** saves any changed category, amount, or dates.
- View the combined budget total and each budget's amount per day.
- View categories in the budget list, with each budget's spending and what is left (shown in red when it is over). Spending counts only expenses in that category and inside the budget's dates. Double-click a budget to see those expenses. When the window is too narrow for every column, the table hides Period and Planned per day instead of scrolling sideways or cutting them off; double-clicking a budget still shows both in its details.
- Reject negative amounts and end dates before start dates in the model.
- Record expenses with an amount and a date (today by default) in the GUI. From **Home → Recent transactions → View all**, select a transaction and choose **Edit expense** to change its amount, date, or category. Saving updates the affected budgets and spending totals.
- View total spending, remaining budget (negative when overspent), and a newest-first list of expenses.
- Select a month in **Analytics** to see spending by category, a comparison with the previous month, and progress on today's active budgets.
- Delete a budget or an expense: select its row and click **Delete budget** or **Delete expense**. The app asks you to confirm first. **Deletes can't be undone.**

The planned daily amount includes both the start and end dates.

- **Budget warnings.** A budget with 80% or more spent is near its limit and shows in amber on Home and in the Budgets table; one that is over shows in red. Saving an expense says where its budget now stands, for example "Expense saved. Dining out has used 88% of its budget: $8.85 left." or, in red, "Expense saved. Dining out is $3.15 over budget."
- **Daily spending allowance.** Home shows, for each active budget, what is left spread over the days left, today and the last day included, and adds those up as "You can spend $X/day across active budgets". Allowances are rounded down to the cent, so following them never overspends. A budget that is used up or over allows $0.00/day.

- **Saving.** The app saves budgets and expenses after every successful change and loads them when it starts, so they remain available after the app is closed and reopened. If the saved file can't be loaded, the app says so and doesn't overwrite it.
- **Exporting.** CSV exports include each expense's tags in a separate Tags column.
- **Entering amounts.** The GUI provides budget entry and update, expense entry, the totals, and the expense list. You type amounts as dollar text, and the model validates them.
- **Duplicate budgets.** Adding a budget for a category that already has one in an overlapping time frame doesn't create a second budget. The app tells you about the existing budget and lets you update it, choose another category, or cancel.
- **Expense categories.** You can give each expense one of the budget categories, and the expense list shows it in a Category column. Expenses saved before categories existed show as Uncategorized.
- **Expense tags.** Add one or more tags while logging an expense. Home, expense history, and budget details show up to two tags per expense. A +N pill counts additional tags. Select any pill to see the full list. Editing the amount, date, or category preserves the tags.
- **Upgrade backup.** The first time the app opens and upgrades a version 1 data file, it first copies the file to `budget.sqlite.v1-backup.sqlite` in the same folder. If that name already exists, it uses a timestamped name instead. It never replaces an existing backup.

## Spending analytics

Choose **Analytics** in the bottom navigation. Select one of the six monthly bars, or focus it with Tab and press Space. The summary shows the transaction count, exact total, and categories from highest to lowest spending. Expenses with no recorded category appear under **Uncategorized**. Future-dated expenses appear on their recorded date.

The current month compares matching dates in the previous month, capped at its last day. For example, $84 spent through November 15 compared with $105 through October 15 shows **$21.00 less**. Earlier bars compare complete calendar months. The summary indicates when the comparison period has no recorded expenses.

**Active category budgets** always shows today's figures, even while exploring a past month. Each budget shows spending through today, its allocation, the remaining balance, spending today, and a daily allowance. The allowance divides the remaining balance by the days left in the budget, including today and the end date. With $30 remaining and five days left, it shows **$6.00/day**. Hover over a repeating allowance to see its exact balance and divisor. Totals and balances retain fractional cents.

Home's allowance includes any future-dated expenses already recorded within the budget period and rounds its daily guidance down to whole cents. Analytics uses expenses through today. Both screens read the existing saved budgets and expenses.

## Design diagrams

- **ER diagram:** [PDF](docs/diagrams/er-diagram.pdf), [editable draw.io file](docs/diagrams/er-diagram.drawio), [online diagram](https://app.diagrams.net/#G16hVoa2NStDSypyUISvJm33lLjafhzmRw).
- **CRC diagram:** [PDF](docs/diagrams/crc-diagram.pdf), [editable draw.io file](docs/diagrams/crc-diagram.drawio), [online diagram](https://app.diagrams.net/#G16C2NSdxEqhffuGSfOl3LX41-kJ2pcPgd).

The ER diagram shows Income allocated to Budget, plus Expense. The CRC diagram covers BudgetModel, Budget, and Expense responsibilities.

## Build and run

Install CMake 3.16 or later, a C++17 compiler, and Qt 6 with the Widgets and SQL modules. The template's CMake file requires Qt 6. On macOS with Homebrew, `brew install cmake qt` installs the build tools.

```sh
cmake -B build
cmake --build build
```

On macOS, open `build/SCU Student Budget.app` from Finder. You can also run `./build/app` on macOS or Linux. On Windows, run `app.exe` from the generated build configuration directory. GitHub Actions builds the app and runs unit tests on pushes and pull requests.

## Run the unit tests

After building, run:

```sh
cd build
ctest --output-on-failure
```

`tests/test_expense_totals.cpp` contains Xiaochao Zhou's test. It starts with a $100.00 budget, adds expenses of $12.50, $23.75, and $5.99, and checks spending and remaining budget after each addition. The final totals are $42.24 spent and $57.76 remaining. Overspending produces a negative remaining balance.

`tests/test_expense_invalid_inputs.cpp` contains independent cases for missing amounts (`nullptr`), malformed text, negative amounts, unsupported numeric argument types, and amounts that would overflow. Rejected inputs must provide an error and leave total spending, remaining budget, and the allocated budget unchanged.

`tests/test_expense_precision.cpp` contains separate cases for preserving fractional cents, exact decimal accumulation, tiny positive expenses, negative fractional remaining balances, and the supported numeric limit. `tests/test_decimal_cents.cpp` verifies the underlying exact decimal arithmetic.

The user-facing `addExpense()` API takes **decimal text in dollars**, using `QString` or UTF-8 C-string input. Pass `"12.99"` for $12.99; the model converts it exactly to `1299` cents by shifting decimal digits. Pass `"12.345"` for $12.345; it remains `1234.5` cents. Fractional cents are retained without rounding or truncation. Adding `"12.505"` and `"23.755"` produces exactly `3626` cents ($36.26). Small positive amounts are retained, and overspending produces a negative fractional remaining balance.

Spending and remaining balances use `DecimalCents`, an exact decimal value backed by decimal digits. Read its canonical cents representation with `.toString()`; these getters no longer return `qint64`, because that would discard fractional cents. Existing whole-cent comparisons remain valid. Budget allocations stay in integer cents. Spending remains limited to the exact value of `qint64::max()` cents, including its fractional boundary.

Amounts enter the function as text so binary floating-point arithmetic cannot alter a value before validation. The expense path performs only decimal parsing and integer digit operations. `addExpense(12.99)`, integer arguments, and externally constructed `DecimalCents` arguments are rejected; callers must supply the original text rather than first converting it to a number. Numeric-looking text is now valid, while text such as `"abc"` remains invalid. Internal cents insertion is private.

The text format uses ASCII digits with an optional decimal fraction, such as `"12"`, `"12.99"`, or `"0.00001"`. Surrounding whitespace is trimmed; leading zeros and extra fractional digits are retained numerically. Exponents, currency symbols, grouping commas, internal whitespace, a leading plus, and missing integer or fractional digits are rejected. Negative amounts are rejected; textual zero, including `"-0.000"`, is valid. Empty text, `nullptr`, NaN/infinity text, booleans, native numeric values, and totals exceeding exactly `9223372036854775807` cents are rejected without changing balances.

Core tests use the vendored doctest header and share the runner in `tests/test_main.cpp`. The separate `analytics_view` test target exercises the real Qt widgets with an offscreen display.

## Project structure

- `src/BudgetModel.*`: holds budgets and expenses, validates rules, and calculates totals. It has no dependency on the view, the controller, or storage.
- `src/DecimalCents.*`: preserves fractional cents with exact decimal arithmetic.
- `src/SpendingAnalytics.*` groups expenses by calendar month and category and calculates the comparison periods.
- `src/AnalyticsView.*` displays the monthly spending graph, selected month's summary and active budgets.
- `src/BudgetController.*`: receives requests from the view as raw text and dates, calls the model, formats money and dates as strings, and pushes the result to the display.
- `src/BudgetDisplay.h`: the abstract interface the controller uses to show a screen or a message. It holds only view-ready strings.
- `src/BudgetView.*`: Qt Widgets forms and tables. It implements `BudgetDisplay`.
- `src/BudgetStore.*`: saves the model to a SQLite file and loads it back through the model's public, validated functions. Expense amounts are stored as exact dollar text, so fractions of a cent are kept. It refuses to save after a failed load, so a file it could not read is never overwritten. It holds a lock file (`<file>.lock`) while open, so a second window on the same file cannot load or save.
- `src/main.cpp`: creates the store, model, controller, and view and connects them. The data is saved in `budget.sqlite` in the per-user app data folder, which on macOS is `~/Library/Application Support/SCU Student Budget/`.
- `tests/CheckLayering.cmake`: the layering check that `ctest` runs as the `layering` test.

The layers follow strict MVC:

- The model knows nothing about the controller, the view, or storage; the store sits beside the model and the controller calls it.
- The view calls only the controller and cannot include the model's headers, so it never sees model types.
- The controller mediates between them and updates the view through `BudgetDisplay`.

CMake builds the model and controller as libraries that do not link Qt Widgets, and `CheckLayering.cmake` fails the `layering` test if a source file includes a header it should not, such as a Widgets header in the model or `BudgetModel.h` in the view.
