/* Aster | HTML date and time input values | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "number.h"
#include "validation.h"
#include <math.h>
#include <stdio.h>

static int two_digits(const char *s)
{
    if (!html_digit((unsigned char)s[0]) || !html_digit((unsigned char)s[1])) return -1;
    return (s[0] - '0') * 10 + s[1] - '0';
}

/* The Gregorian calendar repeats every 400 years. Keep that residue so even
 * a long HTML year needs neither an integer limit nor a host date library. */
static bool valid_calendar(DomInputType type, const char *s, size_t length)
{
    size_t i = 0;
    unsigned year = 0;
    bool positive = false;
    while (i < length && html_digit((unsigned char)s[i])) {
        unsigned digit = (unsigned)(s[i++] - '0');
        year = (year * 10 + digit) % 400;
        positive |= digit != 0;
    }
    if (i < 4 || !positive || i == length || s[i++] != '-') return false;
    bool leap = year % 4 == 0 && (year % 100 != 0 || year == 0);
    if (type == DOM_INPUT_WEEK) {
        if (length - i != 3 || s[i] != 'W') return false;
        int week = two_digits(s + i + 1);
        unsigned prior = (year + 399) % 400;
        unsigned jan1 = (prior + prior / 4 - prior / 100) % 7; /* Monday = 0 */
        return week >= 1 && (week <= 52 || (week == 53 && (jan1 == 3 || (leap && jan1 == 2))));
    }
    if (length - i != (type == DOM_INPUT_MONTH ? 2u : 5u)) return false;
    int month = two_digits(s + i);
    if (month < 1 || month > 12) return false;
    if (type == DOM_INPUT_MONTH) return true;
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int day = two_digits(s + i + 3);
    return s[i + 2] == '-' && day >= 1 && day <= days[month - 1] + (month == 2 && leap);
}

/* Return the shortest representation's length, or zero for invalid syntax. */
static size_t time_length(const char *s, size_t length)
{
    if (length < 5 || length > 12 || s[2] != ':') return 0;
    int hour = two_digits(s), minute = two_digits(s + 3);
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return 0;
    if (length == 5) return 5;
    if (length < 8 || s[5] != ':') return 0;
    int second = two_digits(s + 6);
    if (second < 0 || second > 59) return 0;
    if (length > 8) {
        if (length < 10 || s[8] != '.') return 0;
        for (size_t i = 9; i < length; ++i)
            if (!html_digit((unsigned char)s[i])) return 0;
        while (length > 9 && s[length - 1] == '0') --length;
        if (length > 9) return length;
    }
    return second ? 8 : 5;
}

AsterStatus dom_temporal_sanitize(Aster *owner, DomInputType type, const char *s,
                                  size_t length, HtmlBuffer *out)
{
    if (!length) return ASTER_OK;
    if (type == DOM_INPUT_DATETIME) {
        size_t split = 0;
        while (split < length && s[split] != 'T' && s[split] != ' ') ++split;
        if (split == length || !valid_calendar(DOM_INPUT_DATE, s, split)) return ASTER_OK;
        size_t shortest = time_length(s + split + 1, length - split - 1);
        if (!shortest) return ASTER_OK;
        return html_buffer_append(owner, out, s, split) &&
               html_buffer_append(owner, out, "T", 1) &&
               html_buffer_append(owner, out, s + split + 1, shortest) ? ASTER_OK : ASTER_NOMEM;
    }
    if (type == DOM_INPUT_TIME ? !time_length(s, length) : !valid_calendar(type, s, length))
        return ASTER_OK;
    return html_buffer_append(owner, out, s, length) ? ASTER_OK : ASTER_NOMEM;
}

/* HTML's numeric scale is months for month, milliseconds for all other
 * temporal types. A local date-time uses civil time without a zone offset. */
enum { DAY_MS = 86400000, WEEK_MS = 7 * DAY_MS };
static const double last_epoch_ms = 8640000000000000.0;
static const int month_offsets[] = {0,31,59,90,120,151,181,212,243,273,304,334};

static double january_first(double year)
{
    double prior = year - 1;
    return prior * 365 + floor(prior / 4) - floor(prior / 100) + floor(prior / 400) - 719162;
}

static bool leap_year(int year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}
static double clock_ms(const char *s,size_t length)
{
    double ms=(two_digits(s)*60+two_digits(s+3))*60000;
    if(length>=8)ms+=two_digits(s+6)*1000;
    int weight=100;
    for(size_t i=9;i<length;++i){ms+=(s[i]-'0')*weight;weight/=10;}
    return ms;
}

static double temporal_number(DomInputType type,AsterStringView raw)
{
    if(!raw.length)return NAN;
    const char *s=raw.data;
    if(type==DOM_INPUT_TIME)return time_length(s,raw.length)?clock_ms(s,raw.length):NAN;
    size_t split=raw.length;
    if(type==DOM_INPUT_DATETIME){
        split=0;
        while(split<raw.length && s[split]!='T' && s[split]!=' ')++split;
        if(split==raw.length || !time_length(s+split+1,raw.length-split-1))return NAN;
    }
    if(!valid_calendar(type,s,split))return NAN;
    size_t i=0;
    double year=0;
    unsigned cycle=0;
    while(s[i]!='-'){
        unsigned digit=(unsigned)(s[i++]-'0');
        year=year*10+digit;
        cycle=(cycle*10+digit)%400;
    }
    ++i;
    if(!isfinite(year))return NAN;
    if(type==DOM_INPUT_MONTH)return (year-1970)*12+two_digits(s+i)-1;
    double days=january_first(year);
    if(type==DOM_INPUT_WEEK){
        unsigned prior=(cycle+399)%400;
        unsigned jan4=(prior+prior/4-prior/100+3)%7;
        double monday=days+3-jan4+7*(two_digits(s+i+1)-1);
        return monday*DAY_MS;
    }
    int month=two_digits(s+i);
    bool leap=cycle%4==0 && (cycle%100!=0 || cycle==0);
    days+=month_offsets[month-1]+(month>2 && leap)+two_digits(s+i+3)-1;
    return days*DAY_MS+(type==DOM_INPUT_DATE?0:clock_ms(s+split+1,raw.length-split-1));
}

bool dom_temporal_type(DomInputType type)
{
    return type >= DOM_INPUT_DATE && type <= DOM_INPUT_DATETIME;
}

/* The caller has bounded days to HTML years 1..275760. After removing whole
 * Gregorian cycles, the 365-day estimate can overshoot by at most one year. */
typedef struct { int year, month, day; } CalendarDate;
static CalendarDate calendar_date(int days)
{
    int ordinal = days + 719162;
    int year = 1 + (ordinal / 146097) * 400 + (ordinal % 146097) / 365;
    if (january_first(year) > days) --year;
    int day_of_year = days - (int)january_first(year);
    bool leap = leap_year(year);
    int month = 12;
    while (month > 1 && day_of_year < month_offsets[month - 1] + (month > 2 && leap)) --month;
    return (CalendarDate){year, month, 1 + day_of_year - month_offsets[month - 1] - (month > 2 && leap)};
}

static int weekday(int days)
{
    int index = (days + 3) % 7; /* Thursday, 1970-01-01; Monday = 0 */
    return index < 0 ? index + 7 : index;
}

AsterStatus dom_temporal_get(AsterNode *node, DomInputType type, bool as_date, double *out)
{
    *out = NAN;
    if (!dom_temporal_type(type) || (as_date && type == DOM_INPUT_DATETIME)) return ASTER_UNSUPPORTED;
    AsterStringView raw;
    AsterStatus status = dom_edit_get(node, &raw);
    if (status != ASTER_OK) return status;
    double value = temporal_number(type, raw);
    if (as_date && type == DOM_INPUT_MONTH && isfinite(value)) {
        double offset = floor(value / 12);
        double year = 1970 + offset;
        if (year > 275760) return ASTER_OK;
        int month = (int)(value - 12 * offset);
        value = (january_first(year) + month_offsets[month] + (month >= 2 && leap_year((int)year))) * DAY_MS;
    }
    if (isfinite(value) && (!as_date || fabs(value) <= last_epoch_ms)) *out = value;
    return ASTER_OK;
}

static int format_clock(char *out, size_t capacity, double milliseconds)
{
    /* Reduce first, even for binary64 inputs larger than an int64_t. */
    double offset = fmod(floor(milliseconds), DAY_MS);
    if (offset < 0) offset += DAY_MS;
    int clock = (int)offset;
    int second = clock / 1000 % 60, fraction = clock % 1000;
    int n = snprintf(out, capacity, "%02d:%02d", clock / 3600000, clock / 60000 % 60);
    if (second || fraction) n += snprintf(out + n, capacity - n, ":%02d", second);
    if (fraction) n += snprintf(out + n, capacity - n, ".%03d", fraction);
    return n;
}

AsterStatus dom_temporal_set(AsterNode *node, DomInputType type, bool as_date, double value)
{
    if (!dom_temporal_type(type) || (as_date && type == DOM_INPUT_DATETIME)) return ASTER_UNSUPPORTED;
    char text[40];
    int length = 0;
    if (isfinite(value)) {
        if (type == DOM_INPUT_TIME) {
            length = format_clock(text, sizeof(text), value);
        } else if (type == DOM_INPUT_MONTH && !as_date) {
            double month = round(value);
            if (month >= (1 - 1970) * 12 && month <= (275760 - 1970) * 12 + 8) {
                int ordinal = (int)month + 1970 * 12;
                length = snprintf(text, sizeof(text), "%04d-%02d", ordinal / 12, ordinal % 12 + 1);
            }
        } else if (value >= -719162.0 * DAY_MS && value <= last_epoch_ms) {
            if (type == DOM_INPUT_DATETIME) value = round(value);
            int64_t epoch_ms = (int64_t)floor(value);
            int days = (int)(epoch_ms / DAY_MS) - (epoch_ms % DAY_MS < 0);
            if (type == DOM_INPUT_WEEK) {
                /* Thursday identifies the ISO week-year even across New Year. */
                int thursday = days - weekday(days) + 3;
                int year = calendar_date(thursday).year;
                int week = (thursday - (int)january_first(year)) / 7 + 1;
                length = snprintf(text, sizeof(text), "%04d-W%02d", year, week);
            } else {
                CalendarDate date = calendar_date(days);
                length = snprintf(text, sizeof(text), "%04d-%02d", date.year, date.month);
                if (type != DOM_INPUT_MONTH)
                    length += snprintf(text + length, sizeof(text) - length, "-%02d", date.day);
                if (type == DOM_INPUT_DATETIME) {
                    text[length++] = 'T';
                    length += format_clock(text + length, sizeof(text) - length, value);
                }
            }
        }
    }
    return dom_edit_set(node, text, (size_t)length);
}

AsterStatus dom_temporal_clock_width(AsterNode *n,DomInputType type,AsterStringView raw,size_t *width)
{
    /* Only the clock matters for display precision, including a minimum that
     * starts off the minute/second boundary. Keep the DOM value untouched. */
    AsterStringView values[]={raw,dom_control_attr(n,"min",NULL)};
    size_t precision=5;
    for(size_t i=0;i<2;++i){
        AsterStringView part=values[i];
        if(type==DOM_INPUT_DATETIME){
            size_t split=0;
            while(split<part.length && part.data[split]!='T' && part.data[split]!=' ')++split;
            if(split==part.length || !valid_calendar(DOM_INPUT_DATE,part.data,split))continue;
            part.data+=split+1;part.length-=split+1;
        }
        size_t length=time_length(part.data,part.length);
        if(length>8)precision=12;
        else if(length>5 && precision<8)precision=8;
    }
    double step=0;bool valid=false;
    AsterStatus status=dom_number_parse(n->document->owner,dom_control_attr(n,"step",NULL),false,&step,&valid);
    if(status!=ASTER_OK)return status;
    if(valid && step>0){
        if(fmod(step,1)!=0)precision=12;
        else if(fmod(step,60)!=0 && precision<8)precision=8;
    }
    *width=precision;
    return ASTER_OK;
}

AsterStatus dom_temporal_constraints(AsterNode *n, DomInputType type, bool stepping, DomNumberConstraints *c)
{
    double min = temporal_number(type, dom_control_attr(n, "min", NULL));
    double max = temporal_number(type, dom_control_attr(n, "max", NULL));
    double base = isfinite(min) ? min : temporal_number(type, dom_control_attr(n, "value", NULL));
    AsterStringView attr = dom_control_attr(n, "step", NULL);
    bool clock = type == DOM_INPUT_TIME || type == DOM_INPUT_DATETIME;
    double scale = clock ? 1000 : type == DOM_INPUT_DATE ? DAY_MS : type == DOM_INPUT_WEEK ? WEEK_MS : 1;
    *c = (DomNumberConstraints){
        .minimum = isfinite(min) ? min : -INFINITY, .maximum = isfinite(max) ? max : INFINITY,
        .has_min = isfinite(min), .has_max = isfinite(max),
        .base = isfinite(base) ? base : type == DOM_INPUT_WEEK ? -3.0 * DAY_MS : 0,
        .step = (clock ? 60 : 1) * scale
    };
    c->any = attr.length == 3 && html_lower(attr.data[0]) == 'a' &&
             html_lower(attr.data[1]) == 'n' && html_lower(attr.data[2]) == 'y';
    if (attr.length && !c->any) {
        double parsed;
        bool valid;
        AsterStatus status = dom_number_parse(n->document->owner, attr, false, &parsed, &valid);
        if (status != ASTER_OK) return status;
        if (valid && parsed > 0) c->step = parsed * scale;
    }
    if (stepping) {
        /* A stepped value must fit the field's calendar and resolution. The
         * intrinsic limits do not change the authored base or range validity. */
        double low = -719162.0 * DAY_MS, high = last_epoch_ms;
        if (type == DOM_INPUT_MONTH) {
            low = (1 - 1970) * 12;
            high = (275760 - 1970) * 12 + 8;
        } else if (type == DOM_INPUT_TIME) {
            low = 0;
            high = DAY_MS - 1;
        } else if (type == DOM_INPUT_WEEK) {
            high -= weekday((int)(last_epoch_ms / DAY_MS)) * (double)DAY_MS;
        }
        double quantum = clock ? 1 : scale;
        c->step = fmax(1, round(c->step / quantum)) * quantum;
        c->minimum = fmax(c->minimum, low);
        c->maximum = fmin(c->maximum, high);
        c->has_min = c->has_max = true;
    }
    return ASTER_OK;
}

AsterStatus dom_temporal_flags(AsterNode *n, DomInputType type, unsigned mask, unsigned *flags)
{
    double value;
    AsterStatus status = dom_temporal_get(n, type, false, &value);
    if (status != ASTER_OK || !isfinite(value)) return status;
    DomNumberConstraints c;
    status = dom_temporal_constraints(n, type, false, &c);
    if (status != ASTER_OK) return status;
    if (type == DOM_INPUT_TIME && c.minimum > c.maximum) {
        if (value > c.maximum && value < c.minimum) *flags |= DOM_OVERFLOW | DOM_UNDERFLOW;
    } else {
        if (value < c.minimum) *flags |= DOM_UNDERFLOW;
        if (value > c.maximum) *flags |= DOM_OVERFLOW;
    }
    if ((mask & DOM_STEP_MISMATCH) && !dom_number_on_step(value, &c, false)) *flags |= DOM_STEP_MISMATCH;
    return ASTER_OK;
}
