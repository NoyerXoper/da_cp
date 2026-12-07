local function fmt(x)
    local s
    if x >= 100 then
        s = string.format("%.0f", x)
    elseif x >= 10 then
        s = string.format("%.1f", x)
    elseif x >= 1 then
        s = string.format("%.2f", x)
    else
        s = string.format("%.3f", x)
    end
    return (s:gsub("%.", ","))
end

local rows = {}
local f = assert(io.open("bench_data.csv", "r"))
for line in f:lines() do
    local n, t_fft, t_naive = line:match("^(%d+),([%d%.]+),([%d%.]*)$")
    if n then
        rows[#rows + 1] = {
            n = tonumber(n),
            fft = tonumber(t_fft),
            naive = t_naive ~= "" and tonumber(t_naive) or nil,
        }
    end
end
f:close()

local out = {
    "\\begin{tabular}{rrrr}",
    "  \\hline",
    "  $N$ & БПФ, мс & Наивное ДПФ, мс & Разница, раз \\\\",
    "  \\hline",
}
for _, r in ipairs(rows) do
    local cells = {r.n, fmt(r.fft)}
    if r.naive then
        cells[#cells + 1] = fmt(r.naive)
        cells[#cells + 1] = fmt(r.naive / r.fft)
    else
        cells[#cells + 1] = "---"
        cells[#cells + 1] = "---"
    end
    out[#out + 1] = "  " .. table.concat(cells, " & ") .. " \\\\"
end
out[#out + 1] = "  \\hline"
out[#out + 1] = "\\end{tabular}"

tex.print(out)
